#include "loop.h"

#include <cerrno>
#include <chrono>
#include <cstdio>
#include <cstring>
#include <filesystem>
#include <fstream>
#include <iterator>
#include <string>

#include <fcntl.h>
#include <unistd.h>

namespace hw {

int64_t monotonic_ms()
{
    using namespace std::chrono;
    return duration_cast<milliseconds>(steady_clock::now().time_since_epoch()).count();
}

bool on_espresso()
{
    std::ifstream in("/proc/device-tree/compatible");
    const std::string text{std::istreambuf_iterator<char>(in), {}};
    return text.find("samsung,espresso") != std::string::npos;
}

bool VbusNotify::open()
{
    namespace fs = std::filesystem;
    std::error_code ec;
    for (const auto& e :
         fs::directory_iterator("/sys/bus/platform/drivers/twl6030_usb", ec)) {
        const fs::path attr = e.path() / "vbus";
        if (!fs::exists(attr, ec))
            continue;
        Fd fd(::open(attr.c_str(), O_RDONLY | O_CLOEXEC));
        if (fd.ok()) {
            fd_ = std::move(fd);
            rearm();
            return true;
        }
    }
    return false;
}

void VbusNotify::rearm() const
{
    if (!fd_.ok())
        return;
    char buf[32];
    ::lseek(fd_.get(), 0, SEEK_SET);
    while (::read(fd_.get(), buf, sizeof buf) > 0) {
    }
}

void ChargeLoop::open()
{
    if (!chip_.open())
        std::fprintf(stderr, "SMB136 not reachable: no chip writes\n");
    if (!gpadc_.find("twl6030"))
        std::fprintf(stderr, "TWL6030 GPADC not found: VBUS unknown\n");
    if (!stmpe_.find("stmpe"))
        std::fprintf(stderr, "STMPE811 ADC not found: cable checks fail\n");
}

charge::Facts ChargeLoop::read_facts(std::optional<charge::CableKind> detected) const
{
    charge::Facts f;
    f.now_ms = monotonic_ms();
    f.vbus_mv = gpadc_.read_int("in_voltage10_input").value_or(-1);
    f.chip = chip_.read();
    f.battery = read_battery();
    f.detected = detected;
    return f;
}

void ChargeLoop::set_charging(bool enable)
{
    if (dry_run || enable == !ta_en_paused_)
        return;
    // Paused: drive TA_EN high. Enabled: an input again, so the board's
    // pull (charging on) is in charge, as before the daemon.
    if (enable ? ta_en_.set_input() : ta_en_.set_output(true)) {
        ta_en_paused_ = !enable;
        std::fprintf(stderr, "charging %s\n", enable ? "enabled" : "paused");
    } else {
        std::fprintf(stderr, "TA_EN: %s\n", std::strerror(errno));
    }
}

void ChargeLoop::release_ta_en()
{
    set_charging(true);
}

ChargeLoop::Result ChargeLoop::iterate()
{
    std::optional<charge::CableKind> detected;
    Result r;
    for (int pass = 0; pass < 4; pass++) {
        r.facts = read_facts(detected);
        const charge::Decision d = charge::decide(r.facts, state, cfg);
        state = d.state;
        r.actions = d.actions;
        detected.reset();
        if (r.actions.detect) {
            detected = detect_cable(stmpe_);
        } else if (r.actions.apply_hc) {
            std::fprintf(stderr, "apply HC%s\n", dry_run ? " (dry run)" : "");
            if (dry_run)
                break;
            if (!chip_.apply_high_current())
                std::fprintf(stderr, "apply HC: I2C write failed\n");
        } else if (r.actions.apply_default) {
            std::fprintf(stderr, "apply default%s\n", dry_run ? " (dry run)" : "");
            if (dry_run)
                break;
            if (!chip_.apply_default())
                std::fprintf(stderr, "apply default: I2C write failed\n");
        } else {
            break;
        }
    }
    set_charging(r.actions.charge_enable);
    return r;
}

int restore()
{
    Smb136 chip;
    int rc = 0;
    if (chip.open()) {
        if (charge::classify(chip.read()) == charge::ChipMode::HighCurrent &&
            !chip.apply_default())
            rc = 1;
    }
    GpioLine ta_en("4a310000", 13);
    ta_en.set_input();
    return rc;
}

}  // namespace hw
