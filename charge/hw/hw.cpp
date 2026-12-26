#include "hw.h"

#include <algorithm>
#include <cerrno>
#include <chrono>
#include <climits>
#include <cstdio>
#include <cstring>
#include <filesystem>
#include <fstream>
#include <thread>

#include <fcntl.h>
#include <linux/gpio.h>
#include <linux/i2c-dev.h>
#include <linux/i2c.h>
#include <sys/ioctl.h>
#include <unistd.h>

namespace fs = std::filesystem;

namespace hw {

namespace {

constexpr uint8_t kSmbAddr = 0x4D;
constexpr const char* kSmbBus = "i2c-gpio5";
constexpr const char* kConsumer = "espresso-charged";

std::optional<std::string> read_line(const fs::path& path)
{
    std::ifstream in(path);
    std::string s;
    if (!in || !std::getline(in, s))
        return std::nullopt;
    return s;
}

std::optional<int> parse_int(const std::optional<std::string>& s)
{
    if (!s)
        return std::nullopt;
    errno = 0;
    char* end = nullptr;
    const long v = std::strtol(s->c_str(), &end, 10);
    if (errno || end == s->c_str() || v < INT_MIN || v > INT_MAX)
        return std::nullopt;
    return static_cast<int>(v);
}

void sleep_ms(int ms)
{
    std::this_thread::sleep_for(std::chrono::milliseconds(ms));
}

}  // namespace

Fd& Fd::operator=(Fd&& o) noexcept
{
    if (this != &o) {
        if (fd_ >= 0)
            ::close(fd_);
        fd_ = o.fd_;
        o.fd_ = -1;
    }
    return *this;
}

Fd::~Fd()
{
    if (fd_ >= 0)
        ::close(fd_);
}

// ---- SMB136 ----------------------------------------------------------------

bool Smb136::open()
{
    // The bus number depends on probe order: find it by its DT name.
    std::error_code ec;
    for (const auto& e : fs::directory_iterator("/sys/bus/i2c/devices", ec)) {
        const std::string n = e.path().filename();
        if (n.rfind("i2c-", 0) != 0)
            continue;
        // DT adapters are named after the device, e.g. "i2c-gpio5".
        if (read_line(e.path() / "name").value_or("").find(kSmbBus) == std::string::npos)
            continue;
        Fd fd(::open(("/dev/" + n).c_str(), O_RDWR | O_CLOEXEC));
        if (!fd.ok())
            return false;
        if (::ioctl(fd.get(), I2C_SLAVE, kSmbAddr) < 0)
            return false;
        fd_ = std::move(fd);
        return true;
    }
    return false;
}

std::optional<uint8_t> Smb136::read_byte(uint8_t reg) const
{
    i2c_smbus_data data{};
    i2c_smbus_ioctl_data args{I2C_SMBUS_READ, reg, I2C_SMBUS_BYTE_DATA, &data};
    if (!fd_.ok() || ::ioctl(fd_.get(), I2C_SMBUS, &args) < 0)
        return std::nullopt;
    return static_cast<uint8_t>(data.byte);
}

bool Smb136::write(uint8_t reg, uint8_t value) const
{
    i2c_smbus_data data{};
    data.byte = value;
    i2c_smbus_ioctl_data args{I2C_SMBUS_WRITE, reg, I2C_SMBUS_BYTE_DATA, &data};
    return fd_.ok() && ::ioctl(fd_.get(), I2C_SMBUS, &args) == 0;
}

charge::Registers Smb136::read() const
{
    charge::Registers r;
    const auto r00 = read_byte(0x00), r01 = read_byte(0x01), r05 = read_byte(0x05),
               r31 = read_byte(0x31), r36 = read_byte(0x36);
    if (!r00 || !r01 || !r05 || !r31 || !r36)
        return r;
    r.ok = true;
    r.r00 = *r00;
    r.r01 = *r01;
    r.r05 = *r05;
    r.r31 = *r31;
    r.r36 = *r36;
    return r;
}

bool Smb136::apply_high_current() const
{
    // Order matters: 0x31 first (its bit 7 allows the volatile writes).
    static const uint8_t seq[][2] = {
        {0x31, 0x8C}, {0x00, 0xF4}, {0x05, 0x08}, {0x01, 0xE6}, {0x03, 0x8C},
        {0x04, 0x28}, {0x06, 0x28}, {0x02, 0xCA}, {0x09, 0x4B},
    };
    for (const auto& rv : seq)
        if (!write(rv[0], rv[1]))
            return false;
    return true;
}

bool Smb136::apply_default() const
{
    return write(0x05, 0x18);
}

// ---- IIO -------------------------------------------------------------------

bool IioDevice::find(const std::string& name_part)
{
    std::error_code ec;
    for (const auto& e : fs::directory_iterator("/sys/bus/iio/devices", ec)) {
        if (read_line(e.path() / "name").value_or("").find(name_part) !=
            std::string::npos) {
            dir_ = e.path();
            return true;
        }
    }
    return false;
}

std::optional<int> IioDevice::read_int(const std::string& attr) const
{
    if (dir_.empty())
        return std::nullopt;
    return parse_int(read_line(fs::path(dir_) / attr));
}

// ---- GPIO ------------------------------------------------------------------

namespace {

// /dev/gpiochipN of the OMAP4 bank at `addr`: its sysfs path holds the address.
std::string chip_for_bank(const std::string& addr)
{
    std::error_code ec;
    for (const auto& e : fs::directory_iterator("/sys/bus/gpio/devices", ec)) {
        const std::string real = fs::canonical(e.path(), ec).string();
        if (!ec && real.find(addr + ".gpio") != std::string::npos)
            return "/dev/" + e.path().filename().string();
    }
    return {};
}

void fill_config(gpio_v2_line_config& cfg, bool output, bool high)
{
    std::memset(&cfg, 0, sizeof cfg);
    cfg.flags = output ? GPIO_V2_LINE_FLAG_OUTPUT : GPIO_V2_LINE_FLAG_INPUT;
    if (output) {
        cfg.num_attrs = 1;
        cfg.attrs[0].attr.id = GPIO_V2_LINE_ATTR_ID_OUTPUT_VALUES;
        cfg.attrs[0].attr.values = high ? 1 : 0;
        cfg.attrs[0].mask = 1;
    }
}

}  // namespace

bool GpioLine::request(bool output, bool high)
{
    const std::string chip = chip_for_bank(bank_addr_);
    if (chip.empty())
        return false;
    Fd chip_fd(::open(chip.c_str(), O_RDWR | O_CLOEXEC));
    if (!chip_fd.ok())
        return false;
    gpio_v2_line_request req{};
    req.offsets[0] = offset_;
    req.num_lines = 1;
    std::strncpy(req.consumer, kConsumer, sizeof req.consumer - 1);
    fill_config(req.config, output, high);
    if (::ioctl(chip_fd.get(), GPIO_V2_GET_LINE_IOCTL, &req) < 0)
        return false;
    req_ = Fd(req.fd);
    return true;
}

bool GpioLine::reconfigure(bool output, bool high)
{
    gpio_v2_line_config cfg;
    fill_config(cfg, output, high);
    return ::ioctl(req_.get(), GPIO_V2_LINE_SET_CONFIG_IOCTL, &cfg) == 0;
}

bool GpioLine::set_output(bool high)
{
    return req_.ok() ? reconfigure(true, high) : request(true, high);
}

bool GpioLine::set_input()
{
    return req_.ok() ? reconfigure(false, false) : request(false, false);
}

// ---- battery and cable type -----------------------------------------------

charge::Battery read_battery()
{
    const fs::path dir = "/sys/class/power_supply/max170xx_battery";
    const auto cap = parse_int(read_line(dir / "capacity"));
    const auto temp = parse_int(read_line(dir / "temp"));
    const auto cur = parse_int(read_line(dir / "current_avg"));
    charge::Battery b;
    if (!cap || !temp || !cur)
        return b;
    b.ok = true;
    b.capacity = *cap;
    b.temp_dc = *temp;
    b.current_ma = *cur / 1000;
    // µAh; optional (only the time-to-full estimate needs them).
    if (const auto now = parse_int(read_line(dir / "charge_now")))
        b.charge_now_mah = *now / 1000;
    if (const auto full = parse_int(read_line(dir / "charge_full")))
        b.charge_full_mah = *full / 1000;
    return b;
}

charge::CableKind detect_cable(const IioDevice& stmpe)
{
    GpioLine sel1("4805b000", 26);  // GPIO 154, USB_SEL1
    GpioLine sel2("48055000", 28);  // GPIO 60, USB_SEL2
    int samples[5];
    bool ok = sel1.set_output(false) && sel2.set_output(true);
    if (ok) {
        sleep_ms(200);  // stock: 150 ms for the line voltage to rise
        for (int& s : samples) {
            const auto v = stmpe.read_int("in_voltage6_raw");
            if (!v) {
                ok = false;
                break;
            }
            s = *v;
            sleep_ms(5);
        }
    }
    // Back to inputs either way: the pad pulls route USB to the AP again.
    sel1.set_input();
    sel2.set_input();
    if (!ok)
        return charge::CableKind::Unknown;
    std::sort(std::begin(samples), std::end(samples));
    const int mean = (samples[1] + samples[2] + samples[3]) / 3;
    std::fprintf(stderr, "detect: ch6 %d %d %d %d %d, mean %d\n", samples[0],
                 samples[1], samples[2], samples[3], samples[4], mean);
    return mean > 1150 ? charge::CableKind::Ac : charge::CableKind::Usb;
}

}  // namespace hw
