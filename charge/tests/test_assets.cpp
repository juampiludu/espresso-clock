// The charger screen's embedded assets decode, and the screen draws in
// every state without touching memory it should not (run under ASan too).
#include "draw.h"

#include <cstdio>
#include <vector>

int main()
{
    lpm::Assets assets;
    if (!assets.load()) {
        std::fprintf(stderr, "assets do not decode\n");
        return 1;
    }
    if (assets.get("digit_0").a.empty() || assets.get("battery").w != 316) {
        std::fprintf(stderr, "unexpected asset sizes\n");
        return 1;
    }
    std::vector<uint32_t> px(1024 * 600);
    const lpm::Canvas c{px.data(), 1024, 600, 1024};
    for (int s = 0; s <= static_cast<int>(charge::PowerState::PausedTemp); s++)
        for (int cap : {0, 5, 15, 67, 100})
            lpm::draw_charger_screen(c, assets, cap, static_cast<charge::PowerState>(s));
    std::puts("lpm assets: all tests passed");
    return 0;
}
