// espresso-charged: runs the charge core (ADR 0004) against the real
// hardware. It reads the facts, asks decide() what to do, does it, publishes
// /run/espresso-charged/state, and sleeps until the next tick or a uevent.
//
//   espresso-charged             run (systemd Type=notify, watchdog)
//   espresso-charged --dry-run   run, but never write the charger, TA_EN or
//                                power state (the cable check still runs)
//   espresso-charged --status    read everything once, print, exit
//   espresso-charged --restore   chip back to ~500 mA, TA_EN released (for
//                                ExecStopPost)
//   --hold-at N                  testing: hold the charge at N % (resume at
//                                N - 5) instead of 100 %
#include "charge_core.h"
#include "loop.h"

#include <cerrno>
#include <chrono>
#include <csignal>
#include <cstdio>
#include <cstdlib>
#include <cstring>
#include <filesystem>
#include <fstream>
#include <iterator>
#include <string>

#include <fcntl.h>
#include <linux/netlink.h>
#include <poll.h>
#include <sys/signalfd.h>
#include <sys/socket.h>
#include <sys/un.h>
#include <unistd.h>

namespace {

constexpr const char* kStateDir = "/run/espresso-charged";

// sd_notify without libsystemd: one datagram to $NOTIFY_SOCKET.
void sd_notify(const char* msg)
{
    const char* path = std::getenv("NOTIFY_SOCKET");
    if (!path || !*path)
        return;
    hw::Fd fd(::socket(AF_UNIX, SOCK_DGRAM | SOCK_CLOEXEC, 0));
    if (!fd.ok())
        return;
    sockaddr_un addr{};
    addr.sun_family = AF_UNIX;
    const size_t len = std::strlen(path);
    if (len >= sizeof addr.sun_path)
        return;
    std::memcpy(addr.sun_path, path, len);
    if (addr.sun_path[0] == '@')
        addr.sun_path[0] = '\0';  // abstract namespace
    ::sendto(fd.get(), msg, std::strlen(msg), 0, reinterpret_cast<sockaddr*>(&addr),
             static_cast<socklen_t>(offsetof(sockaddr_un, sun_path) + len));
}

// Kernel uevents (USB gadget, power_supply): a second wake-up source.
hw::Fd open_uevents()
{
    hw::Fd fd(::socket(AF_NETLINK, SOCK_DGRAM | SOCK_CLOEXEC | SOCK_NONBLOCK,
                       NETLINK_KOBJECT_UEVENT));
    if (!fd.ok())
        return fd;
    sockaddr_nl addr{};
    addr.nl_family = AF_NETLINK;
    addr.nl_groups = 1;
    if (::bind(fd.get(), reinterpret_cast<sockaddr*>(&addr), sizeof addr) < 0)
        return hw::Fd();
    return fd;
}

// Drains pending uevents; true if one is about power or the USB cable.
bool relevant_uevent(int fd)
{
    bool relevant = false;
    char buf[4096];
    for (;;) {
        const ssize_t n = ::recv(fd, buf, sizeof buf - 1, 0);
        if (n <= 0)
            break;
        buf[n] = '\0';
        for (const char* p = buf; p < buf + n; p += std::strlen(p) + 1)
            if (!std::strcmp(p, "SUBSYSTEM=power_supply") ||
                !std::strcmp(p, "SUBSYSTEM=extcon"))
                relevant = true;
    }
    return relevant;
}

void write_state(const std::string& text)
{
    const std::string path = std::string(kStateDir) + "/state";
    const std::string tmp = path + ".tmp";
    {
        std::ofstream out(tmp, std::ios::trunc);
        if (!out)
            return;
        out << text;
    }
    std::rename(tmp.c_str(), path.c_str());
}

// What the log mentions when it changes (not the fast-moving numbers).
std::string summary(const std::string& status)
{
    std::string out;
    for (const char* key : {"state=", "cable=", "mode=", "weak=", "charging=", "discharge_notice="}) {
        const size_t at = status.find(key);
        if (at != std::string::npos)
            out += status.substr(at, status.find('\n', at) - at) + ' ';
    }
    return out;
}

struct Daemon {
    hw::ChargeLoop loop;
    bool powering_off = false;
    std::string last_summary, last_status;

    int64_t iterate()
    {
        const hw::ChargeLoop::Result r = loop.iterate();
        const std::string status = charge::format_status(r.facts, loop.state);
        const std::string sum = summary(status);
        if (sum != last_summary) {
            std::fprintf(stderr, "%s\n", sum.c_str());
            last_summary = sum;
        }
        if (status != last_status) {
            write_state(status);
            last_status = status;
        }
        if (r.actions.poweroff && !powering_off) {
            std::fprintf(stderr, "battery low: powering off%s\n",
                         loop.dry_run ? " (dry run)" : "");
            if (!loop.dry_run) {
                powering_off = true;
                std::system("systemctl poweroff");
            }
        }
        return r.actions.next_tick_ms;
    }
};

}  // namespace

int main(int argc, char** argv)
{
    Daemon d;
    bool status_only = false;
    for (int i = 1; i < argc; i++) {
        const std::string arg = argv[i];
        if (arg == "--dry-run")
            d.loop.dry_run = true;
        else if (arg == "--status")
            status_only = true;
        else if (arg == "--restore")
            return hw::restore();
        else if (arg == "--hold-at" && i + 1 < argc) {
            const int n = std::atoi(argv[++i]);
            if (n < 50 || n > 100) {
                std::fprintf(stderr, "--hold-at: 50..100\n");
                return 2;
            }
            d.loop.cfg.hold_at = n;
            d.loop.cfg.resume_below = n - 5;
        }
        else {
            std::fprintf(stderr, "usage: %s [--dry-run] [--hold-at N] | --status | --restore\n",
                         argv[0]);
            return 2;
        }
    }

    if (!hw::on_espresso()) {
        std::fprintf(stderr, "not a Galaxy Tab 2 (espresso): refusing to run\n");
        return 1;
    }
    d.loop.open();

    if (status_only) {
        const charge::Facts f = d.loop.read_facts(std::nullopt);
        std::printf("vbus_mv=%d chip_ok=%d 0x05=0x%02x 0x31=0x%02x 0x36=0x%02x "
                    "mode=%d\n",
                    f.vbus_mv, f.chip.ok, f.chip.r05, f.chip.r31, f.chip.r36,
                    static_cast<int>(charge::classify(f.chip)));
        std::printf("detect: %d (0 unknown, 1 usb, 2 ac)\n",
                    f.vbus_mv >= d.loop.cfg.cable_present_mv
                        ? static_cast<int>(hw::detect_cable(d.loop.stmpe()))
                        : 0);
        return 0;
    }

    sigset_t mask;
    sigemptyset(&mask);
    sigaddset(&mask, SIGTERM);
    sigaddset(&mask, SIGINT);
    sigprocmask(SIG_BLOCK, &mask, nullptr);
    hw::Fd sig(::signalfd(-1, &mask, SFD_CLOEXEC | SFD_NONBLOCK));
    hw::Fd uevents = open_uevents();
    hw::VbusNotify vbus;
    if (!vbus.open())
        std::fprintf(stderr, "twl6030_usb vbus not found: plug-ins wait for the tick\n");

    std::fprintf(stderr, "espresso-charged started%s\n", d.loop.dry_run ? " (dry run)" : "");
    if (const charge::Registers r = d.loop.chip().read(); r.ok)
        std::fprintf(stderr, "chip at start: 00=%02x 01=%02x 05=%02x 31=%02x 36=%02x\n",
                     r.r00, r.r01, r.r05, r.r31, r.r36);
    sd_notify("READY=1");
    for (;;) {
        const int64_t tick = d.iterate();
        sd_notify("WATCHDOG=1");
        pollfd fds[3] = {{sig.get(), POLLIN, 0},
                         {uevents.get(), POLLIN, 0},
                         {vbus.fd(), POLLPRI, 0}};
        const int64_t deadline = hw::monotonic_ms() + tick;
        for (;;) {
            const int64_t left = deadline - hw::monotonic_ms();
            if (left <= 0)
                break;
            const int n = ::poll(fds, 3, static_cast<int>(left));
            if (n < 0 && errno != EINTR)
                break;
            if (fds[0].revents & POLLIN) {
                std::fprintf(stderr, "stopping\n");
                sd_notify("STOPPING=1");
                d.loop.release_ta_en();
                return 0;
            }
            if (fds[2].revents & (POLLPRI | POLLERR)) {
                // Let VBUS settle, then look at everything again.
                ::poll(nullptr, 0, 300);
                vbus.rearm();
                break;
            }
            if ((fds[1].revents & POLLIN) && relevant_uevent(uevents.get())) {
                // Let the cable settle a little, then look at everything again.
                ::poll(nullptr, 0, 300);
                relevant_uevent(uevents.get());
                break;
            }
        }
    }
}
