#include "display.h"

#include <cerrno>
#include <cstdio>
#include <cstring>
#include <fstream>
#include <string>

#include <drm/drm.h>
#include <fcntl.h>
#include <sys/ioctl.h>
#include <sys/mman.h>
#include <unistd.h>

namespace lpm {

namespace {

constexpr const char* kBacklight = "/sys/class/backlight/backlight/brightness";

uint64_t ptr(const void* p)
{
    return reinterpret_cast<uintptr_t>(p);
}

// /dev/dri/cardN whose driver is omapdrm (the other card is the SGX).
hw::Fd open_omapdrm()
{
    for (int i = 0; i < 4; i++) {
        const std::string path = "/dev/dri/card" + std::to_string(i);
        hw::Fd fd(::open(path.c_str(), O_RDWR | O_CLOEXEC));
        if (!fd.ok())
            continue;
        char name[32] = {};
        drm_version v{};
        v.name = name;
        v.name_len = sizeof name - 1;
        if (::ioctl(fd.get(), DRM_IOCTL_VERSION, &v) == 0 &&
            std::strcmp(name, "omapdrm") == 0)
            return fd;
    }
    return hw::Fd();
}

}  // namespace

Display::~Display()
{
    if (map_)
        ::munmap(map_, size_);
}

bool Display::open()
{
    fd_ = open_omapdrm();
    if (!fd_.ok()) {
        std::fprintf(stderr, "display: no omapdrm card\n");
        return false;
    }
    const int fd = fd_.get();

    drm_mode_card_res res{};
    if (::ioctl(fd, DRM_IOCTL_MODE_GETRESOURCES, &res) < 0)
        return false;
    std::vector<uint32_t> fbs(res.count_fbs), crtcs(res.count_crtcs),
        conns(res.count_connectors), encs(res.count_encoders);
    res.fb_id_ptr = ptr(fbs.data());
    res.crtc_id_ptr = ptr(crtcs.data());
    res.connector_id_ptr = ptr(conns.data());
    res.encoder_id_ptr = ptr(encs.data());
    if (::ioctl(fd, DRM_IOCTL_MODE_GETRESOURCES, &res) < 0)
        return false;

    for (uint32_t id : conns) {
        drm_mode_get_connector c{};
        c.connector_id = id;
        if (::ioctl(fd, DRM_IOCTL_MODE_GETCONNECTOR, &c) < 0)
            continue;
        if (c.connection != 1 || c.count_modes == 0)  // 1: connected
            continue;
        std::vector<drm_mode_modeinfo> modes(c.count_modes);
        std::vector<uint32_t> c_encs(c.count_encoders);
        std::vector<uint32_t> props(c.count_props);
        std::vector<uint64_t> values(c.count_props);
        c.modes_ptr = ptr(modes.data());
        c.encoders_ptr = ptr(c_encs.data());
        c.props_ptr = ptr(props.data());
        c.prop_values_ptr = ptr(values.data());
        if (::ioctl(fd, DRM_IOCTL_MODE_GETCONNECTOR, &c) < 0)
            continue;
        mode_ = modes[0];
        for (const auto& m : modes)
            if (m.type & DRM_MODE_TYPE_PREFERRED) {
                mode_ = m;
                break;
            }
        // The CRTC behind the connector's encoder, or the first it can use.
        drm_mode_get_encoder e{};
        e.encoder_id = c.encoder_id ? c.encoder_id : (c_encs.empty() ? 0 : c_encs[0]);
        if (::ioctl(fd, DRM_IOCTL_MODE_GETENCODER, &e) < 0)
            continue;
        crtc_id_ = e.crtc_id;
        for (size_t i = 0; !crtc_id_ && i < crtcs.size(); i++)
            if (e.possible_crtcs & (1u << i))
                crtc_id_ = crtcs[i];
        conn_id_ = id;
        break;
    }
    if (!conn_id_ || !crtc_id_) {
        std::fprintf(stderr, "display: no connected panel\n");
        return false;
    }

    drm_mode_create_dumb dumb{};
    dumb.width = mode_.hdisplay;
    dumb.height = mode_.vdisplay;
    dumb.bpp = 32;
    if (::ioctl(fd, DRM_IOCTL_MODE_CREATE_DUMB, &dumb) < 0)
        return false;
    handle_ = dumb.handle;
    pitch_ = dumb.pitch;
    size_ = dumb.size;

    drm_mode_fb_cmd fb{};
    fb.width = mode_.hdisplay;
    fb.height = mode_.vdisplay;
    fb.pitch = pitch_;
    fb.bpp = 32;
    fb.depth = 24;
    fb.handle = handle_;
    if (::ioctl(fd, DRM_IOCTL_MODE_ADDFB, &fb) < 0)
        return false;
    fb_id_ = fb.fb_id;

    drm_mode_map_dumb map{};
    map.handle = handle_;
    if (::ioctl(fd, DRM_IOCTL_MODE_MAP_DUMB, &map) < 0)
        return false;
    map_ = ::mmap(nullptr, size_, PROT_READ | PROT_WRITE, MAP_SHARED, fd, map.offset);
    if (map_ == MAP_FAILED) {
        map_ = nullptr;
        return false;
    }
    back_.assign(static_cast<size_t>(pitch_ / 4) * mode_.vdisplay, 0);

    std::ifstream in(kBacklight);
    in >> saved_backlight_;
    std::fprintf(stderr, "display: %ux%u, connector %u, crtc %u\n", mode_.hdisplay,
                 mode_.vdisplay, conn_id_, crtc_id_);
    return true;
}

Canvas Display::canvas()
{
    return {back_.data(), mode_.hdisplay, mode_.vdisplay, static_cast<int>(pitch_ / 4)};
}

void Display::present()
{
    if (map_)
        std::memcpy(map_, back_.data(), back_.size() * 4);
}

void Display::set_backlight(int level)
{
    std::ofstream out(kBacklight);
    out << level;
}

bool Display::on(int brightness)
{
    if (!lit_) {
        drm_mode_crtc c{};
        c.crtc_id = crtc_id_;
        c.fb_id = fb_id_;
        c.set_connectors_ptr = ptr(&conn_id_);
        c.count_connectors = 1;
        c.mode = mode_;
        c.mode_valid = 1;
        if (::ioctl(fd_.get(), DRM_IOCTL_MODE_SETCRTC, &c) < 0) {
            std::fprintf(stderr, "display: set CRTC: %s (another DRM master?)\n",
                         std::strerror(errno));
            return false;
        }
        lit_ = true;
    }
    set_backlight(brightness);
    return true;
}

void Display::off()
{
    set_backlight(0);
    if (!lit_)
        return;
    drm_mode_crtc c{};
    c.crtc_id = crtc_id_;
    ::ioctl(fd_.get(), DRM_IOCTL_MODE_SETCRTC, &c);
    lit_ = false;
}

void Display::restore_backlight()
{
    if (saved_backlight_ >= 0)
        set_backlight(saved_backlight_);
}

}  // namespace lpm
