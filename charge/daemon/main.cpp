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
#include "hw.h"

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

int64_t monotonic_ms()
{
    using namespace std::chrono;
    return duration_cast<milliseconds>(steady_clock::now().time_since_epoch()).count();
}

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

// twl6030-usb's "vbus" attribute: the driver calls sysfs_notify() on every
// VBUS interrupt, so poll() on it (POLLPRI) wakes us on plug and unplug.
// No uevent is sent for a wall charger: there is no charger driver.
hw::Fd open_vbus_notify()
{
    namespace fs = std::filesystem;
    std::error_code ec;
    for (const auto& e :
         fs::directory_iterator("/sys/bus/platform/drivers/twl6030_usb", ec)) {
        const fs::path attr = e.path() / "vbus";
        if (!fs::exists(attr, ec))
            continue;
        hw::Fd fd(::open(attr.c_str(), O_RDONLY | O_CLOEXEC));
        if (fd.ok())
            return fd;
    }
    return hw::Fd();
}

// A sysfs attribute is re-armed by reading it from the start.
void rearm(int fd)
{
    char buf[32];
    ::lseek(fd, 0, SEEK_SET);
    while (::read(fd, buf, sizeof buf) > 0) {
    }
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
    bool dry_run = false;
    hw::Smb136 chip;
    hw::IioDevice gpadc, stmpe;
    hw::GpioLine ta_en{"4a310000", 13};  // GPIO 13, charging enabled when low
    bool ta_en_paused = false;
    bool powering_off = false;
    charge::Config cfg;
    charge::State state;
    std::string last_summary, last_status;

    charge::Facts read_facts(std::optional<charge::CableKind> detected) const
    {
        charge::Facts f;
        f.now_ms = monotonic_ms();
        f.vbus_mv = gpadc.read_int("in_voltage10_input").value_or(-1);
        f.chip = chip.read();
        f.battery = hw::read_battery();
        f.detected = detected;
        return f;
    }

    void set_charging(bool enable)
    {
        if (dry_run || enable == !ta_en_paused)
            return;
        // Paused: drive TA_EN high. Enabled: an input again, so the board's
        // pull (charging on) is in charge, as before the daemon.
        if (enable ? ta_en.set_input() : ta_en.set_output(true)) {
            ta_en_paused = !enable;
            std::fprintf(stderr, "charging %s\n", enable ? "enabled" : "paused");
        } else {
            std::fprintf(stderr, "TA_EN: %s\n", std::strerror(errno));
        }
    }

    // One iteration: decide, act, and decide again on fresh readings after a
    // detection or a write (that pass is what verifies the write).
    int64_t iterate()
    {
        std::optional<charge::CableKind> detected;
        charge::Facts f;
        charge::Actions a;
        for (int pass = 0; pass < 4; pass++) {
            f = read_facts(detected);
            const charge::Decision d = charge::decide(f, state, cfg);
            state = d.state;
            a = d.actions;
            detected.reset();
            if (a.detect) {
                detected = hw::detect_cable(stmpe);
            } else if (a.apply_hc) {
                std::fprintf(stderr, "apply HC%s\n", dry_run ? " (dry run)" : "");
                if (dry_run)
                    break;
                if (!chip.apply_high_current())
                    std::fprintf(stderr, "apply HC: I2C write failed\n");
            } else if (a.apply_default) {
                std::fprintf(stderr, "apply default%s\n", dry_run ? " (dry run)" : "");
                if (dry_run)
                    break;
                if (!chip.apply_default())
                    std::fprintf(stderr, "apply default: I2C write failed\n");
            } else {
                break;
            }
        }
        set_charging(a.charge_enable);

        const std::string status = charge::format_status(f, state);
        const std::string sum = summary(status);
        if (sum != last_summary) {
            std::fprintf(stderr, "%s\n", sum.c_str());
            last_summary = sum;
        }
        if (status != last_status) {
            write_state(status);
            last_status = status;
        }
        if (a.poweroff && !powering_off) {
            std::fprintf(stderr, "battery low: powering off%s\n",
                         dry_run ? " (dry run)" : "");
            if (!dry_run) {
                powering_off = true;
                std::system("systemctl poweroff");
            }
        }
        return a.next_tick_ms;
    }
};

bool on_espresso()
{
    std::ifstream in("/proc/device-tree/compatible");
    const std::string text{std::istreambuf_iterator<char>(in), {}};
    return text.find("samsung,espresso") != std::string::npos;
}

int restore()
{
    hw::Smb136 chip;
    int rc = 0;
    if (chip.open()) {
        if (charge::classify(chip.read()) == charge::ChipMode::HighCurrent &&
            !chip.apply_default())
            rc = 1;
    }
    hw::GpioLine ta_en("4a310000", 13);
    ta_en.set_input();
    return rc;
}

}  // namespace

int main(int argc, char** argv)
{
    Daemon d;
    bool status_only = false;
    for (int i = 1; i < argc; i++) {
        const std::string arg = argv[i];
        if (arg == "--dry-run")
            d.dry_run = true;
        else if (arg == "--status")
            status_only = true;
        else if (arg == "--restore")
            return restore();
        else if (arg == "--hold-at" && i + 1 < argc) {
            const int n = std::atoi(argv[++i]);
            if (n < 50 || n > 100) {
                std::fprintf(stderr, "--hold-at: 50..100\n");
                return 2;
            }
            d.cfg.hold_at = n;
            d.cfg.resume_below = n - 5;
        }
        else {
            std::fprintf(stderr, "usage: %s [--dry-run] [--hold-at N] | --status | --restore\n",
                         argv[0]);
            return 2;
        }
    }

    if (!on_espresso()) {
        std::fprintf(stderr, "not a Galaxy Tab 2 (espresso): refusing to run\n");
        return 1;
    }
    if (!d.chip.open())
        std::fprintf(stderr, "SMB136 not reachable: no chip writes\n");
    if (!d.gpadc.find("twl6030"))
        std::fprintf(stderr, "TWL6030 GPADC not found: VBUS unknown\n");
    if (!d.stmpe.find("stmpe"))
        std::fprintf(stderr, "STMPE811 ADC not found: cable checks fail\n");

    if (status_only) {
        const charge::Facts f = d.read_facts(std::nullopt);
        std::printf("vbus_mv=%d chip_ok=%d 0x05=0x%02x 0x31=0x%02x 0x36=0x%02x "
                    "mode=%d\n",
                    f.vbus_mv, f.chip.ok, f.chip.r05, f.chip.r31, f.chip.r36,
                    static_cast<int>(charge::classify(f.chip)));
        std::printf("detect: %d (0 unknown, 1 usb, 2 ac)\n",
                    f.vbus_mv >= d.cfg.cable_present_mv
                        ? static_cast<int>(hw::detect_cable(d.stmpe))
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
    hw::Fd vbus = open_vbus_notify();
    if (vbus.ok())
        rearm(vbus.get());
    else
        std::fprintf(stderr, "twl6030_usb vbus not found: plug-ins wait for the tick\n");

    std::fprintf(stderr, "espresso-charged started%s\n", d.dry_run ? " (dry run)" : "");
    if (const charge::Registers r = d.chip.read(); r.ok)
        std::fprintf(stderr, "chip at start: 00=%02x 01=%02x 05=%02x 31=%02x 36=%02x\n",
                     r.r00, r.r01, r.r05, r.r31, r.r36);
    sd_notify("READY=1");
    for (;;) {
        const int64_t tick = d.iterate();
        sd_notify("WATCHDOG=1");
        pollfd fds[3] = {{sig.get(), POLLIN, 0},
                         {uevents.get(), POLLIN, 0},
                         {vbus.get(), POLLPRI, 0}};
        const int64_t deadline = monotonic_ms() + tick;
        for (;;) {
            const int64_t left = deadline - monotonic_ms();
            if (left <= 0)
                break;
            const int n = ::poll(fds, 3, static_cast<int>(left));
            if (n < 0 && errno != EINTR)
                break;
            if (fds[0].revents & POLLIN) {
                std::fprintf(stderr, "stopping\n");
                sd_notify("STOPPING=1");
                d.set_charging(true);
                return 0;
            }
            if (fds[2].revents & (POLLPRI | POLLERR)) {
                // Let VBUS settle, then look at everything again.
                ::poll(nullptr, 0, 300);
                rearm(vbus.get());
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
