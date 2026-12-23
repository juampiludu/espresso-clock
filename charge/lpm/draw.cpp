#include "draw.h"

#include <algorithm>
#include <cmath>
#include <string>

namespace lpm {

namespace {

// The canvas's colors (the app's night look): white ink, outline and "%"
// white at 78 %, the label at 72 %, green, amber and the danger token.
constexpr uint32_t kBackground = 0x000000;
constexpr uint32_t kInk = 0xFFFFFF;
constexpr uint32_t kOutline = 0xC7C7C7;
constexpr uint32_t kLabel = 0xB8B8B8;
constexpr uint32_t kGreen = 0x86DFA0;
constexpr uint32_t kAmber = 0xFFD38A;
constexpr uint32_t kDanger = 0xFFB4A8;

// Layout of the canvas artboard: a centred column of the battery group
// (316 x 156), the percent row (112 px line box) and the label, 30 px apart.
constexpr int kGroupW = 316, kGroupH = 156, kRowH = 112, kGap = 30, kPercentGap = 4;
constexpr int kFillX = 18, kFillY = 18, kFillH = 120, kFillMaxW = 264, kFillMinW = 24;
constexpr float kFillRadius = 20;

void blend(const Canvas& c, int x, int y, uint32_t color, unsigned alpha)
{
    if (x < 0 || y < 0 || x >= c.w || y >= c.h || alpha == 0)
        return;
    uint32_t& p = c.px[y * c.stride + x];
    if (alpha >= 255) {
        p = color;
        return;
    }
    const auto mix = [alpha](uint32_t dst, uint32_t src) {
        return (dst * (255 - alpha) + src * alpha + 127) / 255;
    };
    p = (mix((p >> 16) & 0xFF, (color >> 16) & 0xFF) << 16) |
        (mix((p >> 8) & 0xFF, (color >> 8) & 0xFF) << 8) | mix(p & 0xFF, color & 0xFF);
}

// An asset at its frame's origin (fx, fy), tinted.
void stamp(const Canvas& c, const Mask& m, int fx, int fy, uint32_t color)
{
    for (int y = 0; y < m.h; y++)
        for (int x = 0; x < m.w; x++)
            blend(c, fx + m.x + x, fy + m.y + y, color, m.a[size_t(y) * m.w + x]);
}

// Rounded rectangle, antialiased by its signed distance.
void fill_round_rect(const Canvas& c, int x0, int y0, int w, int h, float r, uint32_t color)
{
    const float cx = x0 + w / 2.f, cy = y0 + h / 2.f, hx = w / 2.f, hy = h / 2.f;
    r = std::min({r, hx, hy});
    for (int y = y0 - 1; y <= y0 + h; y++)
        for (int x = x0 - 1; x <= x0 + w; x++) {
            const float qx = std::fabs(x + 0.5f - cx) - (hx - r);
            const float qy = std::fabs(y + 0.5f - cy) - (hy - r);
            const float d = std::hypot(std::max(qx, 0.f), std::max(qy, 0.f)) +
                            std::min(std::max(qx, qy), 0.f) - r;
            const float cover = std::clamp(0.5f - d, 0.f, 1.f);
            blend(c, x, y, color, unsigned(cover * 255 + 0.5f));
        }
}

}  // namespace

void draw_charger_screen(const Canvas& c, const Assets& assets, int capacity,
                         charge::PowerState state)
{
    using charge::PowerState;
    for (int y = 0; y < c.h; y++)
        std::fill_n(c.px + y * c.stride, c.w, kBackground);
    capacity = std::clamp(capacity, 0, 100);

    const char* label = "label_fast";
    switch (state) {
    case PowerState::ChargingSlow: label = "label_slow"; break;
    case PowerState::DrainingOnCable: label = "label_draining"; break;
    case PowerState::Full: label = "label_full"; break;
    case PowerState::PausedTemp: label = "label_temp"; break;
    default: break;
    }
    const Mask& text = assets.get(label);

    const int label_h = text.line_height;
    const int top = (c.h - (kGroupH + kGap + kRowH + kGap + label_h)) / 2;
    const int gx = (c.w - kGroupW) / 2, gy = top;

    // The battery: outline, fill, icon (dark rim first, then the icon).
    stamp(c, assets.get("battery"), gx, gy, kOutline);
    uint32_t fill = kGreen;
    if (state == PowerState::ChargingSlow || state == PowerState::PausedTemp)
        fill = kAmber;
    if (state == PowerState::DrainingOnCable || capacity <= 15)
        fill = kDanger;
    const int fw = std::max(kFillMinW, int(std::lround(kFillMaxW * capacity / 100.0)));
    fill_round_rect(c, gx + kFillX, gy + kFillY, fw, kFillH, kFillRadius, fill);
    const char* icon = nullptr;
    if (state == PowerState::ChargingFast || state == PowerState::ChargingSlow)
        icon = "bolt";
    else if (state == PowerState::DrainingOnCable)
        icon = "alert";
    else if (state == PowerState::PausedTemp)
        icon = "thermo";
    if (icon) {
        stamp(c, assets.get(std::string(icon) + "_rim"), gx, gy, kBackground);
        stamp(c, assets.get(icon), gx, gy, kInk);
    }

    // The percentage: digits, then "%" on the same baseline.
    const std::string digits = std::to_string(capacity);
    const Mask& pct = assets.get("percent");
    int row_w = kPercentGap + pct.advance;
    for (char d : digits)
        row_w += assets.get(std::string("digit_") + d).advance;
    int x = (c.w - row_w) / 2;
    const int ry = gy + kGroupH + kGap;
    for (char d : digits) {
        const Mask& m = assets.get(std::string("digit_") + d);
        stamp(c, m, x, ry, kInk);
        x += m.advance;
    }
    stamp(c, pct, x + kPercentGap, ry + assets.percent_dy(), kOutline);

    // The label.
    stamp(c, text, (c.w - text.advance) / 2, ry + kRowH + kGap, kLabel);
}

}  // namespace lpm
