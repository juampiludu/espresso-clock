// The charger screen's embedded assets decode, every line the screen can
// write is made of assets that exist, and the screen draws in every state
// without touching memory it should not (run under ASan too).
#include "draw.h"
#include "splash.h"

#include <algorithm>
#include <cstdio>
#include <cstdlib>
#include <string>
#include <vector>

static int failures = 0;

#define CHECK(cond)                                                       \
    do {                                                                  \
        if (!(cond)) {                                                    \
            std::fprintf(stderr, "%s:%d: CHECK(%s) failed\n", __FILE__,   \
                         __LINE__, #cond);                                \
            failures++;                                                   \
        }                                                                 \
    } while (0)

static std::string joined(const std::vector<std::string>& v)
{
    std::string s;
    for (const auto& x : v)
        s += (s.empty() ? "" : " ") + x;
    return s;
}

int main()
{
    using charge::PowerState;
    lpm::Assets assets;
    if (!assets.load()) {
        std::fprintf(stderr, "assets do not decode\n");
        return 1;
    }
    CHECK(!assets.get("digit_0").a.empty());
    CHECK(assets.get("icon_bolt").line_height == 104);

    // The line under the pill.
    const auto line = [](PowerState st, int cap, int minutes) {
        return lpm::status_line({cap, st, minutes, 12, 0});
    };
    CHECK(joined(line(PowerState::ChargingFast, 40, 34)) ==
          "label_eta ldigit_3 ldigit_4 label_min");
    CHECK(joined(line(PowerState::ChargingFast, 40, 68)) ==
          "label_eta ldigit_1 label_h_gap ldigit_1 ldigit_0 label_min");  // 1 h 10 min
    CHECK(joined(line(PowerState::ChargingSlow, 34, 319)) ==
          "label_eta ldigit_5 label_h_gap ldigit_2 ldigit_0 label_min");
    CHECK(joined(line(PowerState::ChargingFast, 20, 179)) == "label_eta ldigit_3 label_h");
    CHECK(joined(line(PowerState::ChargingFast, 99, 4)) == "label_almost");
    CHECK(joined(line(PowerState::ChargingSlow, 80, 0)) == "label_almost");
    CHECK(joined(line(PowerState::ChargingFast, 12, -1)) == "label_fast");  // no estimate yet
    // Never a time while not charging, whatever the number says.
    CHECK(joined(line(PowerState::DrainingOnCable, 41, 30)) == "label_draining");
    CHECK(joined(line(PowerState::Full, 100, 30)) == "label_full");
    CHECK(joined(line(PowerState::PausedTemp, 58, 30)) == "label_temp");

    // Every asset any line or number can use exists.
    std::vector<std::string> names{"colon", "percent", "icon_bolt", "icon_plug",
                                   "icon_alert", "icon_thermo"};
    for (char d = '0'; d <= '9'; d++)
        for (const char* p : {"digit_", "pdigit_", "ldigit_"})
            names.push_back(p + std::string(1, d));
    for (int st = 0; st <= static_cast<int>(PowerState::PausedTemp); st++)
        for (int m : {-1, 0, 7, 59, 60, 61, 125, 600})
            for (const auto& n : line(static_cast<PowerState>(st), 50, m))
                names.push_back(n);
    for (const auto& n : names)
        if (assets.get(n).a.empty()) {
            std::fprintf(stderr, "missing asset %s\n", n.c_str());
            failures++;
        }

    std::vector<uint32_t> px(1024 * 600);
    const lpm::Canvas c{px.data(), 1024, 600, 1024};
    for (int st = 0; st <= static_cast<int>(PowerState::PausedTemp); st++)
        for (int cap : {0, 5, 15, 67, 100})
            for (int m : {-1, 45, 600})
                lpm::draw_charger_screen(c, assets, {cap, static_cast<PowerState>(st), m, 23, 59});
    lpm::draw_charger_screen(c, assets, {50, PowerState::ChargingFast, 30, -1, -1});  // no clock

    // The gradient belongs to the pill, not to the fill: the same column has
    // the same color at any charge. The number is white at any charge.
    const auto at = [&](int x, int y) { return px[size_t(y) * 1024 + size_t(x)]; };
    const auto white = [&] {  // inside the pill, right of the circle
        return std::count(px.begin() + 300 * 1024, px.begin() + 390 * 1024, 0xFFFFFFu);
    };
    lpm::draw_charger_screen(c, assets, {60, PowerState::ChargingFast, 30, 12, 0});
    const uint32_t dark = at(412, 404), empty = at(712, 404);
    const auto ink = white();
    lpm::draw_charger_screen(c, assets, {98, PowerState::ChargingFast, 30, 12, 0});
    CHECK(at(412, 404) == dark);
    CHECK(empty == 0x24272C && at(712, 404) != empty);
    CHECK((at(712, 404) >> 8 & 0xFF) > (dark >> 8 & 0xFF) + 60);  // lighter to the right
    CHECK(ink > 1500 && white() > 1500);

    // The splash: the logo centred on black (only in builds that carry it;
    // a stride wider than the width, as fbdev may have, stays untouched).
    lpm::Mask logo;
    if (lpm::load_logo(logo)) {
        std::vector<uint32_t> fb(1040 * 600, 0xDEADBEEF);
        lpm::draw_splash({fb.data(), 1024, 600, 1040}, logo);
        int x0 = 1024, x1 = -1, y0 = 600, y1 = -1;
        for (int y = 0; y < 600; y++)
            for (int x = 0; x < 1024; x++)
                if (fb[size_t(y) * 1040 + x]) {
                    x0 = std::min(x0, x), x1 = std::max(x1, x);
                    y0 = std::min(y0, y), y1 = std::max(y1, y);
                }
        CHECK(std::abs((x0 + x1) - 1023) <= logo.w / 8);  // ink roughly centred
        CHECK(std::abs((y0 + y1) - 599) <= logo.h / 4);
        CHECK(x0 >= (1024 - logo.w) / 2 && x1 < (1024 + logo.w) / 2 + 1);
        CHECK(fb[1024] == 0xDEADBEEF && fb[1039] == 0xDEADBEEF);  // padding
        const uint32_t white = fb[size_t((y0 + y1) / 2) * 1040 + (x0 + x1) / 2];
        CHECK((white >> 16 & 0xFF) == (white & 0xFF));  // gray: r = b
    } else {
        std::puts("lpm assets: no logo in this build, splash not tested");
    }

    if (failures) {
        std::fprintf(stderr, "%d check(s) failed\n", failures);
        return 1;
    }
    std::puts("lpm assets: all tests passed");
    return 0;
}
