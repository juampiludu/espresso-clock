// Unit tests for the charge core: the cases of ADR 0004's case table, run
// against a small simulated tablet (chip, VBUS, battery and the source).
#include "charge_core.h"

#include <algorithm>
#include <cstdio>
#include <string>

using namespace charge;

static int failures = 0;

#define CHECK(cond)                                                       \
    do {                                                                  \
        if (!(cond)) {                                                    \
            std::fprintf(stderr, "%s:%d: CHECK(%s) failed\n", __FILE__,   \
                         __LINE__, #cond);                                \
            failures++;                                                   \
        }                                                                 \
    } while (0)

namespace {

const Registers kPinControl{true, 0xF4, 0xE5, 0x18, 0x00, 0x05};
const Registers kBootUsb{true, 0x14, 0xE6, 0x08, 0x88, 0x05};
const Registers kHighCurrent{true, 0xF4, 0xE6, 0x08, 0x8C, 0x05};

// The tablet as the daemon would see it, plus what the daemon does to it.
struct Sim {
    Config cfg;
    State state;
    int64_t now = 0;
    int vbus = 0;
    Registers chip = kPinControl;
    Battery bat{true, 80, 300, 100};
    CableKind source = CableKind::Usb;  // what a detection would answer
    bool chip_ignores_writes = false;
    Actions last;
    int hc_writes = 0, default_writes = 0, detections = 0;

    void plug(CableKind kind, const Registers& regs = kPinControl)
    {
        source = kind;
        vbus = kind == CableKind::Ac ? 4980 : 4800;
        chip = regs;
    }
    void unplug()
    {
        vbus = 30;
        chip = kPinControl;  // reload on reinsertion
    }

    Facts facts(std::optional<CableKind> detected = std::nullopt) const
    {
        Facts f;
        f.now_ms = now;
        f.vbus_mv = vbus;
        f.chip = chip;
        f.battery = bat;
        f.detected = detected;
        return f;
    }

    // One daemon iteration, as the daemon runs it: decide, carry out a
    // detection or a write, and decide again on fresh readings (that second
    // pass is what verifies a write), a few passes at most.
    void step()
    {
        std::optional<CableKind> detected;
        for (int pass = 0; pass < 4; pass++) {
            const Decision d = decide(facts(detected), state, cfg);
            state = d.state;
            last = d.actions;
            detected.reset();
            if (d.actions.detect) {
                detections++;
                detected = source;
            } else if (d.actions.apply_hc) {
                hc_writes++;
                if (!chip_ignores_writes)
                    chip = kHighCurrent;
            } else if (d.actions.apply_default) {
                default_writes++;
                if (!chip_ignores_writes)
                    chip.r05 = 0x18;
            } else {
                break;
            }
        }
    }

    // Run for `ms` of wall time at the tick the core asks for.
    void run(int64_t ms)
    {
        // The daemon also wakes on cable events, so whatever the test does
        // next (plug, unplug) happens at `end`, not at the next tick.
        const int64_t end = now + ms;
        for (;;) {
            step();
            if (now >= end)
                break;
            now += std::min<int64_t>(last.next_tick_ms, end - now);
        }
    }

    bool hc() const { return classify(chip) == ChipMode::HighCurrent; }
};

void test_classify()
{
    CHECK(classify(kPinControl) == ChipMode::PinControl);
    CHECK(classify(kBootUsb) == ChipMode::I2cUsb);
    CHECK(classify(kHighCurrent) == ChipMode::HighCurrent);
    CHECK(classify(Registers{}) == ChipMode::Unreadable);
    CHECK(classify(Registers{true, 0, 0, 0x08, 0x80, 0}) == ChipMode::Other);
}

void test_wall_plug_gets_hc()
{
    Sim t;
    t.run(10000);
    t.plug(CableKind::Ac);
    t.step();  // VBUS seen, still settling: no detection yet
    CHECK(t.detections == 0);
    t.run(6000);
    CHECK(t.detections == 1);
    CHECK(t.hc());
    CHECK(t.hc_writes == 1);
    CHECK(t.state.expect_hc);
    CHECK(t.last.next_tick_ms == t.cfg.tick_cable_ms);
}

void test_pc_plug_stays_default()
{
    Sim t;
    t.plug(CableKind::Usb);
    t.run(20000);
    CHECK(t.detections == 1);
    CHECK(!t.hc());
    CHECK(t.hc_writes == 0);
    CHECK(t.state.kind == CableKind::Usb);
}

void test_boot_on_wall_from_bootloader_state()
{
    Sim t;
    t.plug(CableKind::Ac, kBootUsb);
    t.run(6000);
    CHECK(t.hc());
    CHECK(t.hc_writes == 1);
}

void test_unplug_forgets_the_source()
{
    Sim t;
    t.plug(CableKind::Ac);
    t.run(60000);
    CHECK(t.hc());
    t.unplug();
    t.step();
    CHECK(!t.state.cable);
    CHECK(t.state.kind == CableKind::Unknown);
    CHECK(t.last.next_tick_ms == t.cfg.tick_idle_ms);
    CHECK(t.default_writes == 0);  // the chip reset itself
}

void test_fast_swap_wall_to_pc()
{
    Sim t;
    t.plug(CableKind::Ac);
    t.run(120000);
    CHECK(t.hc());
    t.plug(CableKind::Usb);  // within one tick: VBUS never looked absent
    t.run(10000);
    CHECK(t.detections == 2);
    CHECK(t.state.kind == CableKind::Usb);
    CHECK(!t.hc());
    CHECK(!t.state.weak);
}

void test_hiccup_marks_source_weak()
{
    Sim t;
    t.plug(CableKind::Ac);
    t.run(4000);
    CHECK(t.hc());
    t.chip = kPinControl;  // the source cut out and came back: chip reset
    t.run(30000);
    CHECK(t.state.weak);
    CHECK(!t.hc());
    CHECK(t.hc_writes == 1);
    // A short unplug keeps it weak, a real one (>= 10 s) forgets it.
    t.unplug();
    t.run(4000);
    t.plug(CableKind::Ac);
    t.run(10000);
    CHECK(t.state.weak);
    CHECK(!t.hc());
    t.unplug();
    t.run(70000);
    t.plug(CableKind::Ac);
    t.run(10000);
    CHECK(!t.state.weak);
    CHECK(t.hc());
}

void test_dropout_right_after_hc_marks_weak()
{
    Sim t;
    t.plug(CableKind::Ac);
    t.run(4000);
    CHECK(t.hc());
    t.unplug();  // VBUS gone 2 s after HC: the source's protection
    t.run(2000);
    CHECK(t.state.weak);
}

void test_sag_guard()
{
    Sim t;
    t.plug(CableKind::Ac);
    t.run(60000);
    CHECK(t.hc());
    t.vbus = 4300;
    t.run(2000);
    CHECK(t.hc());  // 2 s low: not yet
    t.run(2000);
    CHECK(!t.hc());
    CHECK(t.default_writes == 1);
    CHECK(t.state.weak);
    t.vbus = 4900;
    t.run(20000);
    CHECK(!t.hc());  // stays at 500 mA until unplugged
}

void test_charge_window()
{
    Sim t;
    t.plug(CableKind::Ac);
    t.bat.capacity = 99;
    t.run(10000);
    CHECK(t.last.charge_enable);
    t.bat.capacity = 100;
    t.run(2000);
    CHECK(!t.last.charge_enable);
    CHECK(t.state.hold == Hold::Full);
    CHECK(t.hc());  // the wall still feeds the system
    t.bat.capacity = 95;
    t.run(2000);
    CHECK(!t.last.charge_enable);
    t.bat.capacity = 94;
    t.run(2000);
    CHECK(t.last.charge_enable);
}

void test_chip_full_bit_holds()
{
    Sim t;
    t.plug(CableKind::Ac);
    t.bat.capacity = 98;
    t.run(10000);
    t.chip.r36 |= 0x40;
    t.run(2000);
    CHECK(t.state.hold == Hold::Full);
    CHECK(!t.last.charge_enable);
}

void test_temperature_guards()
{
    Sim t;
    t.plug(CableKind::Ac);
    t.run(10000);
    t.bat.temp_dc = 451;
    t.run(2000);
    CHECK(!t.last.charge_enable);
    t.bat.temp_dc = 420;
    t.run(2000);
    CHECK(!t.last.charge_enable);
    t.bat.temp_dc = 399;
    t.run(2000);
    CHECK(t.last.charge_enable);
    t.bat.temp_dc = -1;
    t.run(2000);
    CHECK(!t.last.charge_enable);
    t.bat.temp_dc = 29;
    t.run(2000);
    CHECK(!t.last.charge_enable);
    t.bat.temp_dc = 30;
    t.run(2000);
    CHECK(t.last.charge_enable);
}

void test_charge_timeout()
{
    Sim t;
    t.cfg.charge_timeout_ms = 60000;
    t.bat.capacity = 97;
    t.plug(CableKind::Ac);
    t.run(30000);
    CHECK(t.last.charge_enable);
    t.run(40000);
    CHECK(t.state.hold == Hold::Timeout);
    CHECK(!t.last.charge_enable);
    t.bat.capacity = 94;
    t.run(2000);
    CHECK(t.last.charge_enable);
}

void test_unreadable_chip_writes_nothing()
{
    Sim t;
    t.plug(CableKind::Ac, Registers{});
    t.run(20000);
    CHECK(t.hc_writes == 0);
    CHECK(t.default_writes == 0);
}

void test_unknown_chip_state_untouched()
{
    Sim t;
    t.plug(CableKind::Ac, Registers{true, 0x00, 0x00, 0x08, 0x80, 0x05});
    t.run(20000);
    CHECK(t.hc_writes == 0);
}

void test_unreadable_vbus_or_battery_drops_hc()
{
    Sim t;
    t.plug(CableKind::Ac);
    t.run(10000);
    CHECK(t.hc());
    t.vbus = -1;
    t.run(2000);
    CHECK(!t.hc());
    t.vbus = 4980;
    t.run(10000);
    CHECK(t.hc());
    t.bat.ok = false;
    t.run(2000);
    CHECK(!t.hc());
}

void test_failed_detection_falls_back_to_usb()
{
    Sim t;
    t.plug(CableKind::Unknown);  // every detection fails
    t.vbus = 4980;
    t.run(30000);
    CHECK(t.detections == 3);
    CHECK(t.state.kind == CableKind::Usb);
    CHECK(!t.hc());
}

void test_write_that_does_not_stick_is_retried_three_times()
{
    Sim t;
    t.chip_ignores_writes = true;
    t.plug(CableKind::Ac);
    t.run(30000);
    CHECK(t.hc_writes == 3);
    CHECK(!t.state.weak);
}

void test_discharge_notice()
{
    Sim t;
    t.plug(CableKind::Ac);
    t.run(60000);
    CHECK(t.state.armed);
    t.unplug();  // power cut
    t.bat.current_ma = -300;
    t.run(50000);
    CHECK(t.state.notice_seq == 0);  // not sustained yet
    t.run(20000);
    CHECK(t.state.notice_seq == 1);
    t.run(600000);
    CHECK(t.state.notice_seq == 1);  // once per occurrence
    // A PC port does not re-arm it.
    t.plug(CableKind::Usb);
    t.run(20000);
    t.unplug();
    t.run(120000);
    CHECK(t.state.notice_seq == 1);
    // Back on the wall, then discharging again: a new notice.
    t.bat.current_ma = 500;
    t.plug(CableKind::Ac);
    t.run(20000);
    t.unplug();
    t.bat.current_ma = -300;
    t.run(120000);
    CHECK(t.state.notice_seq == 2);
}

void test_failed_charger_setup_earns_a_notice()
{
    Sim t;
    t.plug(CableKind::Ac);
    t.run(10000);
    t.bat.current_ma = -200;  // on the wall, charging on, still draining
    t.run(70000);
    CHECK(t.state.notice_seq == 1);
    t.run(600000);
    CHECK(t.state.notice_seq == 1);  // still draining: no repeat
}

void test_no_notice_while_paused_on_purpose()
{
    Sim t;
    t.plug(CableKind::Ac);
    t.bat.capacity = 100;
    t.run(10000);
    CHECK(!t.last.charge_enable);
    t.bat.current_ma = -50;
    t.run(300000);
    CHECK(t.state.notice_seq == 0);
}

void test_poweroff_when_low_unplugged()
{
    Sim t;
    t.bat.capacity = 16;
    t.bat.current_ma = -200;
    t.run(600000);
    CHECK(!t.last.poweroff);
    t.bat.capacity = 15;
    t.run(180000);
    CHECK(!t.last.poweroff);
    t.run(120000);
    CHECK(t.last.poweroff);
}

void test_poweroff_critical_is_faster()
{
    Sim t;
    t.bat.capacity = 9;
    t.bat.current_ma = -200;
    t.run(1);
    CHECK(!t.last.poweroff);
    t.run(60000);
    CHECK(t.last.poweroff);
}

void test_no_poweroff_on_cable_by_default()
{
    Sim t;
    t.plug(CableKind::Usb);
    t.bat.capacity = 12;
    t.bat.current_ma = -150;
    t.run(600000);
    CHECK(!t.last.poweroff);
    t.cfg.poweroff_on_cable = true;
    t.run(300000);
    CHECK(t.last.poweroff);
}

// ---- published power state ------------------------------------------------

void test_state_wall_charges_fast()
{
    Sim t;
    t.bat.current_ma = -500;  // unplugged, app on
    t.run(10000);
    CHECK(t.state.power == PowerState::Unplugged);
    t.plug(CableKind::Ac);
    t.step();  // cable seen, chip still at 500 mA, current still lagging
    CHECK(t.state.power == PowerState::ChargingSlow);
    t.run(4000);
    CHECK(t.hc());
    CHECK(t.state.power == PowerState::ChargingFast);  // grace: current ignored
    t.bat.current_ma = 550;
    t.run(60000);
    CHECK(t.state.power == PowerState::ChargingFast);
    t.unplug();
    t.run(2000);
    CHECK(t.state.power == PowerState::Unplugged);
}

void test_state_slow_charge_vs_draining_on_a_pc()
{
    Sim t;
    t.plug(CableKind::Usb);
    t.bat.current_ma = -80;  // 500 mA is less than the app draws
    t.run(40000);
    CHECK(t.state.power == PowerState::ChargingSlow);  // still in the grace period
    t.run(10000);
    CHECK(t.state.power == PowerState::DrainingOnCable);
    t.bat.current_ma = 10;  // dead band: no change
    t.run(4000);
    CHECK(t.state.power == PowerState::DrainingOnCable);
    t.bat.current_ma = 60;  // screen off: 500 mA is enough again
    t.run(2000);
    CHECK(t.state.power == PowerState::ChargingSlow);
    t.bat.current_ma = -20;  // dead band again
    t.run(4000);
    CHECK(t.state.power == PowerState::ChargingSlow);
}

void test_state_full_while_held()
{
    Sim t;
    t.plug(CableKind::Ac);
    t.bat.capacity = 99;
    t.bat.current_ma = 500;
    t.run(60000);
    CHECK(t.state.power == PowerState::ChargingFast);
    t.bat.capacity = 100;
    t.run(2000);
    CHECK(t.state.power == PowerState::Full);  // grace after the pause
    t.bat.current_ma = 0;  // the charger feeds the tablet, battery at rest
    t.run(120000);
    CHECK(t.state.power == PowerState::Full);
}

void test_state_held_on_a_pc_that_cannot_keep_up()
{
    Sim t;
    t.bat.capacity = 100;
    t.bat.current_ma = -80;
    t.plug(CableKind::Usb);
    t.run(10000);
    CHECK(t.state.power == PowerState::Full);
    t.run(60000);
    CHECK(t.state.power == PowerState::DrainingOnCable);  // honest, not "full"
}

void test_state_paused_by_temperature()
{
    Sim t;
    t.plug(CableKind::Ac);
    t.run(10000);
    t.bat.temp_dc = 451;
    t.bat.current_ma = -300;
    t.run(60000);
    CHECK(t.state.power == PowerState::PausedTemp);
    t.bat.temp_dc = 350;
    t.bat.current_ma = 500;
    t.run(2000);
    CHECK(t.state.power == PowerState::ChargingFast);
}

void test_state_weak_source_is_slow()
{
    Sim t;
    t.plug(CableKind::Ac);
    t.run(4000);
    CHECK(t.state.power == PowerState::ChargingFast);
    t.chip = kPinControl;  // the source cut out: weak, back to 500 mA
    t.run(30000);
    CHECK(t.state.weak);
    CHECK(t.state.power == PowerState::ChargingSlow);
}

// ---- time to full -------------------------------------------------------

void test_eta_only_after_the_current_settles()
{
    Sim t;
    t.bat.current_ma = 700;
    t.bat.charge_now_mah = 2700;
    t.bat.charge_full_mah = 3100;
    t.plug(CableKind::Ac);
    t.run(30000);
    CHECK(t.state.power == PowerState::ChargingFast);
    CHECK(t.state.minutes_to_full == -1);  // still in the grace period
    t.run(60000);
    CHECK(t.state.minutes_to_full == -1);  // averaging, not shown yet
    t.run(120000);
    CHECK(t.state.minutes_to_full == 35);  // 400 mAh at 700 mA: 34.3, rounded up
}

void test_eta_stretches_as_the_current_falls()
{
    Sim t;
    t.bat.current_ma = 700;
    t.bat.charge_now_mah = 2700;
    t.bat.charge_full_mah = 3100;
    t.plug(CableKind::Ac);
    t.run(240000);
    CHECK(t.state.minutes_to_full == 35);
    t.bat.current_ma = 200;  // the charger's constant-voltage phase
    t.run(30000);
    const int soon = t.state.minutes_to_full;
    CHECK(soon > 35 && soon < 120);  // averaged: no jump
    t.run(1800000);
    CHECK(t.state.minutes_to_full >= 118 && t.state.minutes_to_full <= 120);
}

void test_eta_only_while_charging()
{
    Sim t;
    t.bat.current_ma = -200;  // a PC that cannot keep up
    t.bat.charge_now_mah = 2000;
    t.bat.charge_full_mah = 3100;
    t.plug(CableKind::Usb);
    t.run(600000);
    CHECK(t.state.power == PowerState::DrainingOnCable);
    CHECK(t.state.minutes_to_full == -1);

    Sim full;
    full.bat = {true, 100, 300, 50, 3100, 3100};
    full.plug(CableKind::Ac);
    full.run(600000);
    CHECK(full.state.power == PowerState::Full);
    CHECK(full.state.minutes_to_full == -1);

    Sim gone;
    gone.bat = {true, 60, 300, 700, 1900, 3100};
    gone.plug(CableKind::Ac);
    gone.run(600000);
    CHECK(gone.state.minutes_to_full > 0);
    gone.unplug();
    gone.bat.current_ma = -400;
    gone.step();
    CHECK(gone.state.minutes_to_full == -1);

    Sim blind;  // a gauge without charge_now / charge_full
    blind.plug(CableKind::Ac);
    blind.run(600000);
    CHECK(blind.state.minutes_to_full == -1);
}

void test_status_text()
{
    Sim t;
    t.plug(CableKind::Ac);
    t.run(10000);
    const std::string s = format_status(t.facts(), t.state);
    CHECK(s.rfind("state=charging_fast\n", 0) == 0);
    CHECK(s.find("cable=ac\n") != std::string::npos);
    CHECK(s.find("mode=hc\n") != std::string::npos);
    CHECK(s.find("charging=on\n") != std::string::npos);
    CHECK(s.find("discharge_notice=0\n") != std::string::npos);
    CHECK(s.find("minutes_to_full=-1\n") != std::string::npos);  // no gauge data here
    t.unplug();
    t.step();
    const std::string u = format_status(t.facts(), t.state);
    CHECK(u.find("state=unplugged\n") != std::string::npos);
    CHECK(u.find("cable=none\n") != std::string::npos);
    CHECK(u.find("charging=off\n") != std::string::npos);
}

}  // namespace

int main()
{
    test_classify();
    test_wall_plug_gets_hc();
    test_pc_plug_stays_default();
    test_boot_on_wall_from_bootloader_state();
    test_unplug_forgets_the_source();
    test_fast_swap_wall_to_pc();
    test_hiccup_marks_source_weak();
    test_dropout_right_after_hc_marks_weak();
    test_sag_guard();
    test_charge_window();
    test_chip_full_bit_holds();
    test_temperature_guards();
    test_charge_timeout();
    test_unreadable_chip_writes_nothing();
    test_unknown_chip_state_untouched();
    test_unreadable_vbus_or_battery_drops_hc();
    test_failed_detection_falls_back_to_usb();
    test_write_that_does_not_stick_is_retried_three_times();
    test_discharge_notice();
    test_failed_charger_setup_earns_a_notice();
    test_no_notice_while_paused_on_purpose();
    test_poweroff_when_low_unplugged();
    test_poweroff_critical_is_faster();
    test_no_poweroff_on_cable_by_default();
    test_state_wall_charges_fast();
    test_state_slow_charge_vs_draining_on_a_pc();
    test_state_full_while_held();
    test_state_held_on_a_pc_that_cannot_keep_up();
    test_state_paused_by_temperature();
    test_state_weak_source_is_slow();
    test_eta_only_after_the_current_settles();
    test_eta_stretches_as_the_current_falls();
    test_eta_only_while_charging();
    test_status_text();
    if (failures) {
        std::fprintf(stderr, "%d check(s) failed\n", failures);
        return 1;
    }
    std::puts("charge core: all tests passed");
    return 0;
}
