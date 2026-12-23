// Hardware access for espresso-charged: the SMB136 over I2C, the ADCs over
// IIO sysfs, GPIO lines over the character device, the battery over sysfs.
// Every reader reports failure instead of guessing, so the core can stay at
// the status quo when something is missing.
#pragma once

#include "charge_core.h"

#include <optional>
#include <string>

namespace hw {

// File descriptor that closes itself.
class Fd {
public:
    Fd() = default;
    explicit Fd(int fd) : fd_(fd) {}
    Fd(Fd&& o) noexcept : fd_(o.fd_) { o.fd_ = -1; }
    Fd& operator=(Fd&& o) noexcept;
    Fd(const Fd&) = delete;
    Fd& operator=(const Fd&) = delete;
    ~Fd();
    int get() const { return fd_; }
    bool ok() const { return fd_ >= 0; }

private:
    int fd_ = -1;
};

// The SMB136 charger at 0x4D on the bit-banged bus i2c-gpio5.
class Smb136 {
public:
    bool open();
    charge::Registers read() const;
    bool write(uint8_t reg, uint8_t value) const;
    // Samsung's AC sequence (smb136_charger.c), 0x01 = 0xE6.
    bool apply_high_current() const;
    // USB5/1/HC back to pin control: ~500 mA, the plug-in state.
    bool apply_default() const;

private:
    std::optional<uint8_t> read_byte(uint8_t reg) const;
    Fd fd_;
};

// An IIO device found by (part of) its name, e.g. "twl6030" or "stmpe".
class IioDevice {
public:
    bool find(const std::string& name_part);
    std::optional<int> read_int(const std::string& attr) const;

private:
    std::string dir_;
};

// One GPIO line of an OMAP4 bank, held through the GPIO character device.
class GpioLine {
public:
    // bank_addr: the bank's register address as in sysfs, e.g. "48055000".
    GpioLine(std::string bank_addr, unsigned offset)
        : bank_addr_(std::move(bank_addr)), offset_(offset) {}
    bool set_output(bool high);
    bool set_input();  // also what a released line falls back to
    void release() { req_ = Fd(); }

private:
    bool request(bool output, bool high);
    bool reconfigure(bool output, bool high);
    std::string bank_addr_;
    unsigned offset_;
    Fd req_;
};

charge::Battery read_battery();

// Samsung's ADC_CHECK_1: USB switch to the STMPE811 (USB_SEL1 low, USB_SEL2
// high), read channel 6, switch back. Unknown when anything fails.
charge::CableKind detect_cable(const IioDevice& stmpe);

}  // namespace hw
