// The panel through DRM/KMS, without libdrm: one dumb buffer on omapdrm's
// CRTC, plus the backlight. off() turns the backlight and the CRTC off, so
// the display pipeline draws no power while the screen is dark.
#pragma once

#include "hw.h"

#include <cstdint>
#include <vector>

#include <drm/drm_mode.h>

namespace lpm {

struct Canvas {
    uint32_t* px = nullptr;  // XRGB8888
    int w = 0, h = 0, stride = 0;  // stride in pixels
};

class Display {
public:
    ~Display();
    bool open();      // finds omapdrm, its connected panel and a CRTC
    Canvas canvas();  // off-screen buffer: draw here, then present()
    void present();   // copy to the scanout buffer
    bool on(int brightness);
    void off();
    void restore_backlight();  // the level found at open()

private:
    void set_backlight(int level);

    hw::Fd fd_;
    uint32_t conn_id_ = 0, crtc_id_ = 0, fb_id_ = 0, handle_ = 0;
    drm_mode_modeinfo mode_{};
    uint32_t pitch_ = 0;
    uint64_t size_ = 0;
    void* map_ = nullptr;
    std::vector<uint32_t> back_;
    int saved_backlight_ = -1;
    bool lit_ = false;
};

}  // namespace lpm
