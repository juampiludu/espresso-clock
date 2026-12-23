// The charge loop shared by espresso-charged (the OS daemon) and
// espresso-lpm (the charger screen in the initramfs): read the facts, run
// the core, carry out its actions on the hardware.
#pragma once

#include "charge_core.h"
#include "hw.h"

#include <cstdint>
#include <optional>

namespace hw {

int64_t monotonic_ms();

// The device tree says this is a Galaxy Tab 2 (espresso).
bool on_espresso();

// twl6030-usb's "vbus" attribute: the driver calls sysfs_notify() on every
// VBUS interrupt, so poll() on it (POLLPRI) wakes on plug and unplug. A wall
// charger sends no uevent: there is no charger driver.
class VbusNotify {
public:
    bool open();
    int fd() const { return fd_.get(); }
    void rearm() const;  // read the attribute again, from the start

private:
    Fd fd_;
};

class ChargeLoop {
public:
    struct Result {
        charge::Facts facts;
        charge::Actions actions;
    };

    bool dry_run = false;  // never write the chip or TA_EN
    charge::Config cfg;
    charge::State state;

    // Opens the chip and the ADCs; logs what is missing (the core then
    // stays at the status quo for whatever it cannot read).
    void open();
    const Smb136& chip() const { return chip_; }
    const IioDevice& stmpe() const { return stmpe_; }

    charge::Facts read_facts(std::optional<charge::CableKind> detected) const;

    // One iteration: decide, act, and decide again on fresh readings after a
    // detection or a write (that pass is what verifies the write); then
    // TA_EN. Poweroff is left to the caller.
    Result iterate();

    // Charging back on: TA_EN released to its board pull.
    void release_ta_en();

private:
    void set_charging(bool enable);

    Smb136 chip_;
    IioDevice gpadc_, stmpe_;
    GpioLine ta_en_{"4a310000", 13};  // GPIO 13, charging enabled when low
    bool ta_en_paused_ = false;
};

// Chip back to ~500 mA if it is in HC, TA_EN released. 0 on success.
int restore();

}  // namespace hw
