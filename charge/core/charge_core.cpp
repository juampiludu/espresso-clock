#include "charge_core.h"

#include <sstream>

namespace charge {

ChipMode classify(const Registers& regs)
{
    if (!regs.ok)
        return ChipMode::Unreadable;
    if (regs.r05 & 0x10)  // USB5/1/HC under pin control
        return ChipMode::PinControl;
    if (regs.r05 == 0x08) {  // USB5/1/HC under I2C control
        if (regs.r31 == 0x8C)
            return ChipMode::HighCurrent;
        if (regs.r31 == 0x88)
            return ChipMode::I2cUsb;
    }
    return ChipMode::Other;
}

namespace {

void end_plug_in(State& s, int64_t now)
{
    s.cable = false;
    s.absent_since = now;
    s.kind = CableKind::Unknown;
    s.detect_failures = 0;
    s.expect_hc = false;
    s.sag_since = -1;
    s.hc_failures = 0;
    s.hold = Hold::None;
    s.charging_since = -1;
}

// A new plug-in: the chip has been reset, so nothing about it is known.
void start_plug_in(State& s, int64_t now)
{
    s.cable = true;
    s.cable_since = now;
    s.kind = CableKind::Unknown;
    s.detect_failures = 0;
    s.expect_hc = false;
    s.sag_since = -1;
    s.hc_failures = 0;
}

// Cable presence from VBUS, with hysteresis. Unreadable VBUS keeps the last
// answer (the caller treats it as unknown for any write).
void track_cable(State& s, const Facts& f, const Config& cfg)
{
    if (f.vbus_mv < 0)
        return;
    if (!s.cable && f.vbus_mv >= cfg.cable_present_mv) {
        // Only a real unplug forgets that the source was weak.
        if (s.absent_since >= 0 && f.now_ms - s.absent_since >= cfg.weak_clear_ms)
            s.weak = false;
        start_plug_in(s, f.now_ms);
    }
    else if (s.cable && f.vbus_mv < cfg.cable_absent_mv) {
        // A source that drops out soon after HC was applied is a weak one
        // cutting out (its overload protection), not a person unplugging.
        if (s.expect_hc && f.now_ms - s.hc_since < cfg.hiccup_window_ms)
            s.weak = true;
        end_plug_in(s, f.now_ms);
    }
}

void track_temperature(State& s, const Battery& b, const Config& cfg)
{
    if (!b.ok)
        return;
    switch (s.temp) {
    case Temp::Ok:
        if (b.temp_dc > cfg.hot_dc)
            s.temp = Temp::Hot;
        else if (b.temp_dc < cfg.cold_dc)
            s.temp = Temp::Cold;
        break;
    case Temp::Hot:
        if (b.temp_dc < cfg.hot_resume_dc)
            s.temp = Temp::Ok;
        break;
    case Temp::Cold:
        if (b.temp_dc >= cfg.cold_resume_dc)
            s.temp = Temp::Ok;
        break;
    }
}

void track_hold(State& s, const Facts& f, const Config& cfg)
{
    const Battery& b = f.battery;
    if (!s.cable || !b.ok)
        return;
    if (s.hold != Hold::None) {
        if (b.capacity < cfg.resume_below)
            s.hold = Hold::None;
        return;
    }
    const bool chip_full = f.chip.ok && (f.chip.r36 & 0x40);
    if (b.capacity >= cfg.hold_at || chip_full)
        s.hold = Hold::Full;
    else if (s.charging_since >= 0 &&
             f.now_ms - s.charging_since >= cfg.charge_timeout_ms)
        s.hold = Hold::Timeout;
}

void track_notice(State& s, const Facts& f, bool charging_on, const Config& cfg)
{
    const Battery& b = f.battery;
    const bool draining = b.ok && b.current_ma < cfg.discharge_ma;
    // Armed by a wall charger that is doing its job; it stays armed until a
    // notice is shown, so one failure gives one notice.
    if (s.cable && s.kind == CableKind::Ac && b.ok && !draining)
        s.armed = true;
    // Paused on purpose (hold, temperature) is not a failure: no notice.
    const bool counts = draining && (!s.cable || charging_on);
    if (!counts) {
        s.discharging_since = -1;
        return;
    }
    if (s.discharging_since < 0)
        s.discharging_since = f.now_ms;
    if (s.armed && f.now_ms - s.discharging_since >= cfg.notice_after_ms) {
        s.notice_seq++;
        s.armed = false;
    }
}

bool track_low(State& s, const Facts& f, const Config& cfg)
{
    const Battery& b = f.battery;
    const bool on_cable_draining =
        s.cable && cfg.poweroff_on_cable && b.current_ma < cfg.discharge_ma;
    const bool low = b.ok && b.capacity <= cfg.poweroff_at &&
                     (!s.cable || on_cable_draining);
    if (!low) {
        s.low_since = -1;
        return false;
    }
    if (s.low_since < 0)
        s.low_since = f.now_ms;
    const int64_t held = f.now_ms - s.low_since;
    return held >= cfg.poweroff_after_ms ||
           (b.capacity <= cfg.critical_at && held >= cfg.critical_after_ms);
}

}  // namespace

Decision decide(const Facts& f, const State& in, const Config& cfg)
{
    State s = in;
    Actions a;
    const int64_t now = f.now_ms;
    const ChipMode mode = classify(f.chip);

    track_cable(s, f, cfg);

    // A chip that left HC while the cable stayed in was reset by a fast
    // replug or a source cutting out: start over as a new plug-in.
    if (s.cable && s.expect_hc && mode != ChipMode::HighCurrent &&
        mode != ChipMode::Unreadable) {
        if (now - s.hc_since < cfg.hiccup_window_ms)
            s.weak = true;
        start_plug_in(s, now);
    }

    if (s.cable && f.detected) {
        if (*f.detected == CableKind::Unknown) {
            if (++s.detect_failures >= cfg.detect_attempts)
                s.kind = CableKind::Usb;  // the safe answer
        } else {
            s.kind = *f.detected;
        }
    }

    track_temperature(s, f.battery, cfg);
    track_hold(s, f, cfg);

    const bool vbus_known = f.vbus_mv >= 0;
    const bool chip_known = mode != ChipMode::Unreadable;

    // Sag guard: a source that cannot hold its voltage in HC goes back to 500 mA.
    // Time-based, so extra wake-ups (events) do not count as extra samples.
    if (s.expect_hc && vbus_known) {
        if (f.vbus_mv >= cfg.sag_mv)
            s.sag_since = -1;
        else if (s.sag_since < 0)
            s.sag_since = now;
        else if (now - s.sag_since >= cfg.sag_ms)
            s.weak = true;
    }

    // Which chip setup we want. Anything unsure means the status quo.
    const bool want_hc = s.cable && vbus_known && s.kind == CableKind::Ac &&
                         !s.weak && f.battery.ok;

    if (s.cable && vbus_known && s.kind == CableKind::Unknown && !f.detected &&
        now - s.cable_since >= cfg.detect_settle_ms)
        a.detect = true;

    if (chip_known) {
        if (want_hc && mode != ChipMode::HighCurrent) {
            if (s.hc_failures < 3 &&
                (mode == ChipMode::PinControl || mode == ChipMode::I2cUsb)) {
                a.apply_hc = true;
                s.hc_failures++;
            }
        } else if (!want_hc && mode == ChipMode::HighCurrent) {
            a.apply_default = true;
            s.expect_hc = false;
        }
        if (want_hc && mode == ChipMode::HighCurrent && !s.expect_hc) {
            s.expect_hc = true;
            s.hc_since = now;
            s.hc_failures = 0;
        }
    }

    a.charge_enable = s.temp == Temp::Ok && s.hold == Hold::None;
    const bool charging_on = s.cable && a.charge_enable;
    if (charging_on) {
        if (s.charging_since < 0)
            s.charging_since = now;
    } else {
        s.charging_since = -1;
    }

    track_notice(s, f, charging_on, cfg);
    a.poweroff = track_low(s, f, cfg);
    a.next_tick_ms = s.cable ? cfg.tick_cable_ms : cfg.tick_idle_ms;
    return {s, a};
}

std::string format_status(const Facts& f, const State& s)
{
    static const char* kinds[] = {"unknown", "usb", "ac"};
    std::ostringstream out;
    out << "cable=" << (s.cable ? kinds[static_cast<int>(s.kind)] : "none") << '\n'
        << "mode=" << (classify(f.chip) == ChipMode::HighCurrent ? "hc" : "default")
        << '\n'
        << "weak=" << (s.weak ? 1 : 0) << '\n'
        << "charging=";
    if (!s.cable)
        out << "off";
    else if (s.temp == Temp::Hot)
        out << "paused-hot";
    else if (s.temp == Temp::Cold)
        out << "paused-cold";
    else if (s.hold == Hold::Full)
        out << "held-full";
    else if (s.hold == Hold::Timeout)
        out << "held-timeout";
    else
        out << "on";
    out << '\n';
    if (f.battery.ok)
        out << "capacity=" << f.battery.capacity << '\n'
            << "current_ma=" << f.battery.current_ma << '\n';
    out << "discharge_notice=" << s.notice_seq << '\n';
    return out.str();
}

}  // namespace charge
