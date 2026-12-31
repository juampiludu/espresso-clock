#include "draw.h"

#include <algorithm>
#include <cmath>
#include <string>

namespace lpm {

namespace {

constexpr uint32_t kBackground = 0x000000;
constexpr uint32_t kInk = 0xFFFFFF;
constexpr uint32_t kTrack = 0x24272C;
constexpr unsigned kCircleAlpha = 230;  // white at 90 %

// The canvas's three tones: the gradient (dark, middle, light), the line's
// color and the icon's color in its circle.
struct Tone {
    uint32_t from, mid, to, label, icon;
};
constexpr Tone kGreen{0x064A37, 0x2C9E74, 0x56EBA0, 0x86DFA0, 0x0F9C76};
constexpr Tone kAmber{0x573704, 0xBC8628, 0xFFC845, 0xFFD38A, 0xB9801F};
constexpr Tone kDanger{0x6B2217, 0xD06A5A, 0xFF8E78, 0xFFB4A8, 0xB8503F};
// Where the middle tone sits. The percentage ends before the light part, so
// it stays readable in white (user, 2026-12-31).
constexpr float kMidStop = 0.65f;

// Layout of the canvas artboard: a centred column of the time (112 px line
// box), 40 px, the pill (600 x 136), 32 px, the line (31 px line box).
constexpr int kTimeH = 112, kTimeGap = 40, kPillW = 600, kPillH = 136, kLineGap = 32;
constexpr int kCircleInset = 16, kCircle = 104, kPercentGap = 2;

uint32_t channel(uint32_t c, int shift) { return (c >> shift) & 0xFF; }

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
    p = (mix(channel(p, 16), channel(color, 16)) << 16) |
        (mix(channel(p, 8), channel(color, 8)) << 8) | mix(channel(p, 0), channel(color, 0));
}

uint32_t lerp(uint32_t a, uint32_t b, float t)
{
    const auto one = [t](uint32_t x, uint32_t y) {
        return uint32_t(std::lround(float(x) + (float(y) - float(x)) * t));
    };
    return (one(channel(a, 16), channel(b, 16)) << 16) | (one(channel(a, 8), channel(b, 8)) << 8) |
           one(channel(a, 0), channel(b, 0));
}

// The tone's gradient at t = 0 (left end of the pill) .. 1 (right end).
uint32_t gradient(const Tone& tone, float t)
{
    return t < kMidStop ? lerp(tone.from, tone.mid, t / kMidStop)
                        : lerp(tone.mid, tone.to, (t - kMidStop) / (1 - kMidStop));
}

// An asset at its frame's origin (fx, fy).
void stamp(const Canvas& c, const Mask& m, int fx, int fy, uint32_t color)
{
    for (int y = 0; y < m.h; y++)
        for (int x = 0; x < m.w; x++)
            blend(c, fx + m.x + x, fy + m.y + y, color, m.a[size_t(y) * m.w + x]);
}

// Rounded rectangle, antialiased by its signed distance, at `opacity`.
// color_at(px) gives the color of the column px pixels from its left edge.
template <typename ColorAt>
void fill_round_rect(const Canvas& c, int x0, int y0, int w, int h, float r, ColorAt color_at,
                     unsigned opacity = 255)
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
            blend(c, x, y, color_at(std::clamp(x + 0.5f - x0, 0.f, float(w))),
                  unsigned(cover * opacity + 0.5f));
        }
}

int run_width(const Assets& a, const std::vector<std::string>& names)
{
    int w = 0;
    for (const auto& n : names)
        w += a.get(n).advance;
    return w;
}

// Assets side by side from x, on one line box at y.
void draw_run(const Canvas& c, const Assets& a, const std::vector<std::string>& names, int x,
              int y, uint32_t color)
{
    for (const auto& n : names) {
        const Mask& m = a.get(n);
        stamp(c, m, x, y, color);
        x += m.advance;
    }
}

void add_number(std::vector<std::string>& out, const char* prefix, int n)
{
    for (char d : std::to_string(n))
        out.push_back(std::string(prefix) + d);
}

}  // namespace

std::vector<std::string> status_line(const Screen& s)
{
    using charge::PowerState;
    const bool charging =
        s.state == PowerState::ChargingSlow || s.state == PowerState::ChargingFast;
    if (charging && s.minutes_to_full >= 0) {
        if (s.capacity >= 99 || s.minutes_to_full < 1)
            return {"label_almost"};
        std::vector<std::string> out{"label_eta"};
        int m = s.minutes_to_full;
        if (m < 60) {
            add_number(out, "ldigit_", m);
            out.push_back("label_min");
            return out;
        }
        m = (m + 2) / 5 * 5;
        add_number(out, "ldigit_", m / 60);
        if (m % 60 == 0) {
            out.push_back("label_h");
        } else {
            out.push_back("label_h_gap");
            add_number(out, "ldigit_", m % 60);
            out.push_back("label_min");
        }
        return out;
    }
    switch (s.state) {
    case PowerState::ChargingSlow: return {"label_slow"};
    case PowerState::DrainingOnCable: return {"label_draining"};
    case PowerState::Full: return {"label_full"};
    case PowerState::PausedTemp: return {"label_temp"};
    default: return {"label_fast"};
    }
}

void draw_charger_screen(const Canvas& c, const Assets& assets, const Screen& s)
{
    using charge::PowerState;
    for (int y = 0; y < c.h; y++)
        std::fill_n(c.px + y * c.stride, c.w, kBackground);
    const int capacity = std::clamp(s.capacity, 0, 100);

    Tone tone = kGreen;
    if (s.state == PowerState::ChargingSlow || s.state == PowerState::PausedTemp)
        tone = kAmber;
    if (s.state == PowerState::DrainingOnCable || capacity <= 15)
        tone = kDanger;

    const std::vector<std::string> line = status_line(s);
    const int line_h = assets.get(line.front()).line_height;
    const int top = (c.h - (kTimeH + kTimeGap + kPillH + kLineGap + line_h)) / 2;

    // The time, "HH:MM".
    if (s.hour >= 0 && s.minute >= 0) {
        std::vector<std::string> time;
        for (int part : {s.hour, s.minute}) {
            if (!time.empty())
                time.push_back("colon");
            time.push_back(std::string("digit_") + char('0' + part / 10));
            time.push_back(std::string("digit_") + char('0' + part % 10));
        }
        draw_run(c, assets, time, (c.w - run_width(assets, time)) / 2, top, kInk);
    }

    // The pill: track, fill (never ending inside the circle), circle, icon.
    const int px = (c.w - kPillW) / 2, py = top + kTimeH + kTimeGap;
    const float r = kPillH / 2.f;
    fill_round_rect(c, px, py, kPillW, kPillH, r, [](float) { return kTrack; });
    const int fill =
        std::max(kCircleInset * 2 + kCircle, int(std::lround(kPillW * capacity / 100.0)));
    // One gradient for the whole pill, uncovered as it fills.
    fill_round_rect(c, px, py, fill, kPillH, r,
                    [&tone](float x) { return gradient(tone, x / kPillW); });
    const int cx = px + kCircleInset, cy = py + kCircleInset;
    fill_round_rect(c, cx, cy, kCircle, kCircle, kCircle / 2.f, [](float) { return kInk; },
                    kCircleAlpha);
    const char* icon = "icon_bolt";
    if (s.state == PowerState::Full)
        icon = "icon_plug";
    else if (s.state == PowerState::DrainingOnCable)
        icon = "icon_alert";
    else if (s.state == PowerState::PausedTemp)
        icon = "icon_thermo";
    stamp(c, assets.get(icon), cx, cy, tone.icon);

    // The percentage, centred in the pill, always white.
    std::vector<std::string> digits;
    add_number(digits, "pdigit_", capacity);
    const Mask& pct = assets.get("percent");
    const int row_w = run_width(assets, digits) + kPercentGap + pct.advance;
    int x = px + (kPillW - row_w) / 2;
    const int dy = py + (kPillH - assets.get(digits.front()).line_height) / 2;
    for (const auto& n : digits) {
        const Mask& m = assets.get(n);
        stamp(c, m, x, dy, kInk);
        x += m.advance;
    }
    stamp(c, pct, x + kPercentGap, dy + assets.percent_dy(), kInk);

    // The line under the pill.
    draw_run(c, assets, line, (c.w - run_width(assets, line)) / 2, py + kPillH + kLineGap,
             tone.label);
}

}  // namespace lpm
