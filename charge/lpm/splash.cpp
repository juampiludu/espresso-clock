#include "splash.h"

#include "lpm_logo_png.h"

#include <cerrno>
#include <cstdio>
#include <cstring>
#include <filesystem>
#include <fstream>
#include <string>

#include <fcntl.h>
#include <linux/fb.h>
#include <sys/ioctl.h>
#include <sys/mman.h>
#include <unistd.h>

namespace lpm {

bool load_logo(Mask& out)
{
    return png_logo_len > 0 && decode_gray_png(png_logo, png_logo_len, out);
}

void draw_splash(const Canvas& c, const Mask& logo)
{
    const int x0 = (c.w - logo.w) / 2, y0 = (c.h - logo.h) / 2;
    for (int y = 0; y < c.h; y++) {
        uint32_t* row = c.px + size_t(y) * c.stride;
        for (int x = 0; x < c.w; x++) {
            const int lx = x - x0, ly = y - y0;
            const uint32_t v = lx >= 0 && lx < logo.w && ly >= 0 && ly < logo.h
                                   ? logo.a[size_t(ly) * logo.w + lx]
                                   : 0;
            row[x] = v << 16 | v << 8 | v;  // white over black: gray = coverage
        }
    }
}

namespace {

// fbcon would draw the boot log over the logo: give its consoles to the
// dummy console. (Needs CONFIG_VT_HW_CONSOLE_BINDING.)
void unbind_fbcon()
{
    std::error_code ec;
    for (const auto& e : std::filesystem::directory_iterator("/sys/class/vtconsole", ec)) {
        std::ifstream name_in(e.path() / "name");
        std::string name;
        std::getline(name_in, name);
        if (name.find("frame buffer") == std::string::npos)
            continue;
        std::ofstream(e.path() / "bind") << 0;
        std::fprintf(stderr, "splash: unbound %s\n", name.c_str());
    }
}

}  // namespace

bool show_splash()
{
    Mask logo;
    if (!load_logo(logo)) {
        std::fprintf(stderr, "splash: this build carries no logo\n");
        return false;
    }
    const int fd = ::open("/dev/fb0", O_RDWR | O_CLOEXEC);
    if (fd < 0) {
        std::fprintf(stderr, "splash: /dev/fb0: %s\n", std::strerror(errno));
        return false;
    }
    fb_var_screeninfo var{};
    fb_fix_screeninfo fix{};
    bool ok = ::ioctl(fd, FBIOGET_VSCREENINFO, &var) == 0 &&
              ::ioctl(fd, FBIOGET_FSCREENINFO, &fix) == 0;
    // 32 bpp with 8-bit channels: gray needs no channel order.
    if (ok && (var.bits_per_pixel != 32 || var.red.length != 8 || var.green.length != 8 ||
               var.blue.length != 8)) {
        std::fprintf(stderr, "splash: fb0 is %u bpp, not XRGB8888\n", var.bits_per_pixel);
        ok = false;
    }
    void* map = ok ? ::mmap(nullptr, fix.smem_len, PROT_READ | PROT_WRITE, MAP_SHARED, fd, 0)
                   : MAP_FAILED;
    if (ok && map == MAP_FAILED) {
        std::fprintf(stderr, "splash: mmap fb0: %s\n", std::strerror(errno));
        ok = false;
    }
    if (ok) {
        unbind_fbcon();
        const size_t stride = fix.line_length / 4;
        uint32_t* first = static_cast<uint32_t*>(map) + var.yoffset * stride + var.xoffset;
        const Canvas c{first, int(var.xres), int(var.yres), int(stride)};
        if ((var.yoffset + var.yres) * size_t(fix.line_length) <= fix.smem_len) {
            draw_splash(c, logo);
            std::fprintf(stderr, "splash: logo on fb0 (%ux%u)\n", var.xres, var.yres);
        } else {
            ok = false;
        }
        ::munmap(map, fix.smem_len);
    }
    ::close(fd);
    return ok;
}

}  // namespace lpm
