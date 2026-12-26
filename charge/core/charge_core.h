// Pure decision core of the espresso-clock charge manager (ADR 0004).
//
// No I/O here: the caller (the espresso-charged daemon, later the initramfs
// charger program) reads the hardware into Facts, calls decide(), carries out
// the Actions and keeps the returned State for the next call. The core is
// level-triggered: every call looks at the whole picture again, so a missed
// event is fixed on the next tick.
#pragma once

#include <cstdint>
#include <optional>
#include <string>

namespace charge {

// What a wall-vs-PC check (Samsung's ADC_CHECK_1) said about the source.
enum class CableKind { Unknown, Usb, Ac };

// SMB136 registers the core looks at. `ok` is false when the read failed.
struct Registers {
    bool ok = false;
    uint8_t r00 = 0, r01 = 0, r05 = 0, r31 = 0, r36 = 0;
};

// How the SMB136 is configured right now.
enum class ChipMode {
    Unreadable,   // I2C read failed
    PinControl,   // factory state after a plug-in: the board pins set ~500 mA
    I2cUsb,       // the bootloader's USB setup (0x31 = 0x88)
    HighCurrent,  // Samsung's AC setup (0x31 = 0x8C under I2C control)
    Other,        // anything else: never touched (fail safe)
};

ChipMode classify(const Registers& regs);

struct Battery {
    bool ok = false;
    int capacity = 0;    // %
    int temp_dc = 0;     // tenths of °C
    int current_ma = 0;  // average, + = charging
    // The gauge's own idea of the (worn) battery: -1 when unreadable. Only the
    // time-to-full estimate uses them.
    int charge_now_mah = -1;
    int charge_full_mah = -1;
};

struct Facts {
    int64_t now_ms = 0;  // monotonic clock
    int vbus_mv = -1;    // TWL6032 GPADC channel 10, -1 when unreadable
    Registers chip;
    Battery battery;
    // Result of the detection the previous Actions asked for, if one ran.
    std::optional<CableKind> detected;
};

struct Config {
    int cable_present_mv = 4200;  // VBUS above this: a cable is in
    int cable_absent_mv = 3800;   // VBUS below this: no cable
    int64_t detect_settle_ms = 600;  // stock waits 400 + 150 ms after VBUS
    int detect_attempts = 3;         // then assume USB for this plug-in

    int sag_mv = 4400;          // in HC mode, VBUS below this ...
    int64_t sag_ms = 4000;      // ... for this long: back to 500 mA
    int64_t hiccup_window_ms = 30000;  // chip reset this soon after HC: weak
    int64_t weak_clear_ms = 10000;     // unplugged this long: forget "weak"

    int hold_at = 100;       // pause charging at this capacity (or chip full)
    int resume_below = 95;   // resume below this capacity
    int hot_dc = 450, hot_resume_dc = 400;
    int cold_dc = 0, cold_resume_dc = 30;
    int64_t charge_timeout_ms = 10LL * 3600 * 1000;

    int discharge_ma = -30;             // current_avg below this = discharging
    int charging_ma = 30;               // above this = charging; between: no change
    // After a plug-in or a change of setup (HC, pause), current_avg needs ~30 s
    // to follow: the published state trusts the setup, not the current, this long.
    int64_t state_grace_ms = 45000;
    int64_t notice_after_ms = 60000;    // sustained this long: notice

    int poweroff_at = 15;               // capacity at or below this ...
    int64_t poweroff_after_ms = 240000; // ... sustained this long: poweroff
    int critical_at = 10;
    int64_t critical_after_ms = 30000;
    // Also power off at low charge while on a cable that cannot keep up.
    // Off until the charger screen (espresso-lpm) exists: before that, a
    // poweroff on a cable just boots the OS again.
    bool poweroff_on_cable = false;

    // Time to full: (charge_full - charge_now) / the average charging current.
    // The average is exponential with this time constant, so a short dip does
    // not jump the estimate and the current's fall near full stretches it.
    int64_t eta_tau_ms = 180000;
    // Shown only after the current has settled this long (counted after the
    // state grace); before that, no estimate.
    int64_t eta_warmup_ms = 120000;
    int eta_max_min = 24 * 60;  // longer than this: no estimate

    int64_t tick_cable_ms = 2000;
    int64_t tick_idle_ms = 60000;
};

enum class Hold { None, Full, Timeout };

// The one-word power state the app shows (`state=` in the published file).
enum class PowerState {
    Unplugged,        // no cable
    ChargingFast,     // HC and the battery gains charge
    ChargingSlow,     // ~500 mA (PC, phone charger, weak source), still gaining
    DrainingOnCable,  // on a cable, but the battery loses charge
    Full,             // held at 95-100 %: battery at rest, the charger feeds the tablet
    PausedTemp,       // paused: too hot or too cold
};
enum class Temp { Ok, Hot, Cold };

struct State {
    bool cable = false;
    int64_t cable_since = 0;
    int64_t absent_since = -1;  // -1: never seen unplugged

    CableKind kind = CableKind::Unknown;  // for the current plug-in only
    int detect_failures = 0;

    bool expect_hc = false;  // we put the chip in HC and saw it there
    int64_t hc_since = 0;
    int64_t sag_since = -1;
    bool weak = false;  // this source cannot take HC: 500 mA until unplugged
    int hc_failures = 0;

    Hold hold = Hold::None;
    Temp temp = Temp::Ok;
    int64_t charging_since = -1;

    bool armed = false;  // was on a wall charger: a discharge earns a notice
    int64_t discharging_since = -1;
    int notice_seq = 0;

    int64_t low_since = -1;

    PowerState power = PowerState::Unplugged;
    int regime = -1;  // cable setup the current is judged against (see track_power)
    int64_t regime_since = 0;
    bool draining = false;  // current_avg verdict, with a dead band

    // Time to full (track_eta): -1 while not charging or not known yet.
    double eta_current_ma = 0;  // exponential average of the charging current
    int64_t eta_last_ms = -1;   // last sample; -1: not averaging
    int64_t eta_since = 0;      // the average started here
    int minutes_to_full = -1;
};

struct Actions {
    bool detect = false;         // run the wall-vs-PC check, call decide again
    bool apply_hc = false;       // write Samsung's AC sequence (0x01 = 0xE6)
    // Put the chip back to ~500 mA: USB5/1/HC back to pin control
    // (0x05 = 0x18), the state every plug-in starts from.
    bool apply_default = false;
    bool charge_enable = true;   // desired level of TA_EN (true: charging on)
    bool poweroff = false;
    int64_t next_tick_ms = 60000;
};

struct Decision {
    State state;
    Actions actions;
};

Decision decide(const Facts& facts, const State& state, const Config& cfg = {});

const char* power_state_name(PowerState p);

// The published state (/run/espresso-charged/state): key=value lines.
std::string format_status(const Facts& facts, const State& state);

}  // namespace charge
