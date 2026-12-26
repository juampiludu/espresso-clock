// Renders the charger screen to PPM files on the PC, one per state:
//   preview_lpm <out-dir>
#include "draw.h"

#include <cstdio>
#include <string>
#include <vector>

int main(int argc, char** argv)
{
    const std::string dir = argc > 1 ? argv[1] : ".";
    using charge::PowerState;
    const struct {
        const char* name;
        lpm::Screen screen;
    } cases[] = {
        {"fast-40", {40, PowerState::ChargingFast, 70, 22, 16}},
        {"slow-34", {34, PowerState::ChargingSlow, 320, 3, 42}},
        {"fast-12-no-eta", {12, PowerState::ChargingFast, -1, 7, 5}},
        {"full-100", {100, PowerState::Full, -1, 9, 30}},
        {"draining-41", {41, PowerState::DrainingOnCable, -1, 14, 58}},
        {"paused-temp-58", {58, PowerState::PausedTemp, -1, 16, 20}},
        {"fast-90", {90, PowerState::ChargingFast, 34, 22, 16}},
    };
    lpm::Assets assets;
    if (!assets.load())
        return 1;
    std::vector<uint32_t> px(1024 * 600);
    for (const auto& k : cases) {
        const lpm::Canvas c{px.data(), 1024, 600, 1024};
        lpm::draw_charger_screen(c, assets, k.screen);
        const std::string path = dir + "/lpm-" + k.name + ".ppm";
        FILE* f = std::fopen(path.c_str(), "wb");
        if (!f)
            return 1;
        std::fprintf(f, "P6\n1024 600\n255\n");
        for (uint32_t p : px) {
            const unsigned char rgb[3] = {static_cast<unsigned char>(p >> 16),
                                          static_cast<unsigned char>(p >> 8),
                                          static_cast<unsigned char>(p)};
            std::fwrite(rgb, 1, 3, f);
        }
        std::fclose(f);
    }
    return 0;
}
