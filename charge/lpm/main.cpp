// espresso-lpm: the charger screen (4.5b step 3; v2 with the time and the
// time to full, 2026-12-25). The bootloader starts the
// kernel with lpm_boot=1 when a charger powers the tablet on; an initramfs
// hook runs this program before the rootfs is mounted. It charges with the
// same core as espresso-charged, shows the level for a few seconds, then
// keeps the screen dark.
//
//   Power, short press      show the level, or hide it if it is shown
//   volume keys             show the level
//   Power, long press       exit 0: the hook returns and the normal boot goes on
//   long press + Vol+       reboot to recovery
//   long press + Vol-       reboot to download mode
//   unplugged for 3 s       power off
//
//   espresso-lpm --initramfs   from the hook: power off and reboot for real
//   espresso-lpm --splash      draw the boot logo on the console framebuffer
//                              and exit (splash.h; its own initramfs hook)
//   espresso-lpm               test run in the OS (stop the clock app and
//                              espresso-charged first): the exits above are
//                              only logged, then the program ends
#include "draw.h"
#include "loop.h"
#include "splash.h"

#include <algorithm>
#include <cerrno>
#include <csignal>
#include <cstdio>
#include <cstring>
#include <filesystem>
#include <ctime>
#include <string>

#include <fcntl.h>
#include <linux/input.h>
#include <linux/reboot.h>
#include <poll.h>
#include <sys/ioctl.h>
#include <sys/reboot.h>
#include <sys/signalfd.h>
#include <sys/syscall.h>
#include <unistd.h>

namespace {

constexpr int64_t kShowMs = 8000;    // screen on after start, plug-in or a key
constexpr int64_t kLongMs = 1500;    // power key held this long: an exit
constexpr int64_t kUnplugMs = 3000;  // no cable this long: power off
constexpr int kBrightness = 2;       // of 7, as stock
constexpr int kMinBootCapacity = 5;  // below this a long press does not boot

enum class Exit { Boot, PowerOff, Recovery, Download, Signal };

const char* exit_name(Exit e)
{
    switch (e) {
    case Exit::Boot: return "boot";
    case Exit::PowerOff: return "power off";
    case Exit::Recovery: return "reboot recovery";
    case Exit::Download: return "reboot download";
    case Exit::Signal: return "signal";
    }
    return "?";
}

// gpio-keys holds all three keys (power 116, vol+ 115, vol- 114). Its module
// may still be loading when the hook starts: wait for it a little.
hw::Fd open_keys(int64_t wait_ms)
{
    const int64_t until = hw::monotonic_ms() + wait_ms;
    do {
        for (int i = 0; i < 16; i++) {
            const std::string path = "/dev/input/event" + std::to_string(i);
            hw::Fd fd(::open(path.c_str(), O_RDONLY | O_CLOEXEC | O_NONBLOCK));
            if (!fd.ok())
                continue;
            char name[64] = {};
            if (::ioctl(fd.get(), EVIOCGNAME(sizeof name - 1), name) >= 0 &&
                std::strcmp(name, "gpio-keys") == 0)
                return fd;
        }
        ::usleep(200 * 1000);
    } while (hw::monotonic_ms() < until);
    return hw::Fd();
}

// The local time, from the RTC (the kernel copies it at boot: hctosys) and
// /etc/localtime, which the initramfs carries (espresso-lpm.files). An RTC
// that was never set (before 2025) shows no time rather than a wrong one.
struct LocalTime {
    int hour = -1, minute = -1;
    int64_t next_minute_ms = 60000;  // from now
};
LocalTime local_time()
{
    timespec ts{};
    ::clock_gettime(CLOCK_REALTIME, &ts);
    LocalTime t;
    t.next_minute_ms = (60 - ts.tv_sec % 60) * 1000 - ts.tv_nsec / 1000000;
    tm parts{};
    if (localtime_r(&ts.tv_sec, &parts) && parts.tm_year + 1900 >= 2025) {
        t.hour = parts.tm_hour;
        t.minute = parts.tm_min;
    }
    return t;
}

void finish(Exit e, bool initramfs)
{
    std::fprintf(stderr, "exit: %s%s\n", exit_name(e),
                 initramfs || e == Exit::Boot || e == Exit::Signal ? "" : " (test run: not done)");
    if (!initramfs)
        return;
    ::sync();
    switch (e) {
    case Exit::PowerOff:
        ::reboot(RB_POWER_OFF);
        break;
    case Exit::Recovery:
    case Exit::Download:
        ::syscall(SYS_reboot, LINUX_REBOOT_MAGIC1, LINUX_REBOOT_MAGIC2,
                  LINUX_REBOOT_CMD_RESTART2, e == Exit::Recovery ? "recovery" : "download");
        break;
    default:
        break;
    }
}

}  // namespace

int main(int argc, char** argv)
{
    bool initramfs = false, splash = false;
    for (int i = 1; i < argc; i++) {
        if (std::string(argv[i]) == "--initramfs") {
            initramfs = true;
        } else if (std::string(argv[i]) == "--splash") {
            splash = true;
        } else {
            std::fprintf(stderr, "usage: %s [--initramfs | --splash]\n", argv[0]);
            return 2;
        }
    }
    if (!hw::on_espresso()) {
        std::fprintf(stderr, "not a Galaxy Tab 2 (espresso): refusing to run\n");
        return 1;
    }
    if (splash)
        return lpm::show_splash() ? 0 : 1;
    std::error_code ec;
    if (!initramfs && std::filesystem::exists("/run/espresso-charged", ec)) {
        std::fprintf(stderr, "espresso-charged is running: stop it first\n");
        return 1;
    }

    sigset_t mask;
    sigemptyset(&mask);
    sigaddset(&mask, SIGTERM);
    sigaddset(&mask, SIGINT);
    sigprocmask(SIG_BLOCK, &mask, nullptr);
    hw::Fd sig(::signalfd(-1, &mask, SFD_CLOEXEC | SFD_NONBLOCK));

    hw::ChargeLoop loop;
    loop.open();
    hw::VbusNotify vbus;
    if (!vbus.open())
        std::fprintf(stderr, "twl6030_usb vbus not found: plug events wait for the tick\n");

    // Without keys nobody could leave this screen: fail open, boot normally.
    hw::Fd keys = open_keys(10000);
    if (!keys.ok()) {
        std::fprintf(stderr, "no gpio-keys input: continuing the boot\n");
        return 0;
    }
    // Ours alone: in a test run, logind would act on the power key too.
    if (::ioctl(keys.get(), EVIOCGRAB, 1) < 0)
        std::fprintf(stderr, "keys: grab failed (%s): others see them too\n",
                     std::strerror(errno));

    lpm::Assets assets;
    lpm::Display display;
    // Charging matters more than the picture: without either, charge blind.
    const bool have_display = assets.load() && display.open();
    std::fprintf(stderr, "espresso-lpm started%s\n", initramfs ? "" : " (test run)");

    int64_t now = hw::monotonic_ms();
    int64_t next_tick = now, show_until = now + kShowMs;
    int64_t power_down_at = -1, unplugged_since = -1;
    bool long_handled = false, lit_at_press = false, vol_up = false, vol_down = false;
    bool lit = false;
    int capacity = -1;
    lpm::Screen drawn{-2};
    Exit exit = Exit::Signal;

    for (;;) {
        now = hw::monotonic_ms();
        if (now >= next_tick) {
            const hw::ChargeLoop::Result r = loop.iterate();
            next_tick = now + r.actions.next_tick_ms;
            if (r.facts.battery.ok)
                capacity = r.facts.battery.capacity;
            if (loop.state.cable) {
                unplugged_since = -1;
            } else if (unplugged_since < 0) {
                unplugged_since = now;
            }
        }
        if (unplugged_since >= 0 && now - unplugged_since >= kUnplugMs) {
            exit = Exit::PowerOff;
            break;
        }
        if (power_down_at >= 0 && !long_handled && now - power_down_at >= kLongMs) {
            long_handled = true;
            if (vol_up) {
                exit = Exit::Recovery;
                break;
            }
            if (vol_down) {
                exit = Exit::Download;
                break;
            }
            if (capacity < 0 || capacity >= kMinBootCapacity) {
                exit = Exit::Boot;
                break;
            }
            std::fprintf(stderr, "battery at %d %%: too low to boot, keep charging\n", capacity);
            show_until = now + kShowMs;
        }

        // The screen: on for a while after start or a key, dark otherwise.
        const LocalTime clock = local_time();
        if (have_display) {
            if (now < show_until) {
                const lpm::Screen screen{std::max(capacity, 0), loop.state.power,
                                         loop.state.minutes_to_full, clock.hour, clock.minute};
                if (!lit || screen.capacity != drawn.capacity || screen.state != drawn.state ||
                    screen.minutes_to_full != drawn.minutes_to_full ||
                    screen.minute != drawn.minute || screen.hour != drawn.hour) {
                    lpm::draw_charger_screen(display.canvas(), assets, screen);
                    display.present();
                    drawn = screen;
                }
                if (!lit)
                    lit = display.on(kBrightness);
            } else if (lit) {
                display.off();
                lit = false;
            }
        }

        int64_t wake = next_tick;
        if (lit)
            wake = std::min({wake, show_until, now + clock.next_minute_ms});
        if (power_down_at >= 0 && !long_handled)
            wake = std::min(wake, power_down_at + kLongMs);
        if (unplugged_since >= 0)
            wake = std::min(wake, unplugged_since + kUnplugMs);
        pollfd fds[3] = {{keys.get(), POLLIN, 0}, {vbus.fd(), POLLPRI, 0}, {sig.get(), POLLIN, 0}};
        const int n = ::poll(fds, 3, static_cast<int>(std::max<int64_t>(wake - now, 0)));
        if (n < 0 && errno != EINTR)
            break;
        now = hw::monotonic_ms();

        if (fds[2].revents & POLLIN)
            break;  // exit = Signal
        if (fds[1].revents & (POLLPRI | POLLERR)) {
            ::usleep(300 * 1000);  // let VBUS settle
            vbus.rearm();
            next_tick = now;
            show_until = now + kShowMs;
        }
        if (fds[0].revents & POLLIN) {
            input_event ev;
            while (::read(keys.get(), &ev, sizeof ev) == sizeof ev) {
                if (ev.type != EV_KEY || ev.value == 2)  // 2: autorepeat
                    continue;
                const bool down = ev.value == 1;
                if (ev.code == KEY_POWER) {
                    // Decided on release: only then is it known to be short.
                    if (down) {
                        power_down_at = now;
                        long_handled = false;
                        lit_at_press = lit;
                    } else {
                        if (power_down_at >= 0 && !long_handled)
                            show_until = lit_at_press ? now : now + kShowMs;
                        power_down_at = -1;
                    }
                } else if (ev.code == KEY_VOLUMEUP) {
                    vol_up = down;
                    show_until = now + kShowMs;
                } else if (ev.code == KEY_VOLUMEDOWN) {
                    vol_down = down;
                    show_until = now + kShowMs;
                }
            }
        }
    }

    // Booting on: the logo goes on the console framebuffer, which the panel
    // shows as soon as this program lets go of it.
    if (initramfs && exit == Exit::Boot)
        lpm::show_splash();
    // Leaving: back to the state the OS (and espresso-charged) expects.
    if (exit == Exit::Boot || exit == Exit::Signal) {
        loop.release_ta_en();
        if (have_display) {
            display.off();
            display.restore_backlight();
        }
    }
    if (!initramfs)
        hw::restore();  // as the daemon's ExecStopPost leaves it
    finish(exit, initramfs);
    return 0;
}
