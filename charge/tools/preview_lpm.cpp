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
        int capacity;
        PowerState state;
    } cases[] = {
        {"fast-67", 67, PowerState::ChargingFast}, {"slow-34", 34, PowerState::ChargingSlow},
        {"draining-41", 41, PowerState::DrainingOnCable}, {"full-100", 100, PowerState::Full},
        {"paused-temp-58", 58, PowerState::PausedTemp}, {"fast-5", 5, PowerState::ChargingFast},
    };
    lpm::Assets assets;
    if (!assets.load())
        return 1;
    std::vector<uint32_t> px(1024 * 600);
    for (const auto& k : cases) {
        const lpm::Canvas c{px.data(), 1024, 600, 1024};
        lpm::draw_charger_screen(c, assets, k.capacity, k.state);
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
