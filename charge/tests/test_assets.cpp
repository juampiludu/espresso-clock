// The charger screen's embedded assets decode, every line the screen can
// write is made of assets that exist, and the screen draws in every state
// without touching memory it should not (run under ASan too).
#include "draw.h"

#include <cstdio>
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
          "label_eta_slow ldigit_5 label_h_gap ldigit_2 ldigit_0 label_min");
    CHECK(joined(line(PowerState::ChargingFast, 20, 179)) == "label_eta ldigit_3 label_h");
    CHECK(joined(line(PowerState::ChargingFast, 99, 4)) == "label_almost");
    CHECK(joined(line(PowerState::ChargingSlow, 80, 0)) == "label_almost_slow");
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

    if (failures) {
        std::fprintf(stderr, "%d check(s) failed\n", failures);
        return 1;
    }
    std::puts("lpm assets: all tests passed");
    return 0;
}
