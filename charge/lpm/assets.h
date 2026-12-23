// The charger screen's assets: opacity masks exported from the design
// canvas (assets/export.py), embedded in the binary as PNG and decoded once.
#pragma once

#include <cstdint>
#include <string>
#include <vector>

namespace lpm {

struct Mask {
    int w = 0, h = 0;      // the mask's own size
    int x = 0, y = 0;      // ink offset from the asset's frame
    int advance = 0;       // text: width of the glyph's box (letter spacing included)
    int line_height = 0;   // text: height of the line box
    std::vector<uint8_t> a;  // coverage, row by row
};

class Assets {
public:
    bool load();  // false if any asset fails to decode
    const Mask& get(const std::string& name) const;
    int percent_dy() const;  // "%" box below the digits' box (baseline aligned)

private:
    std::vector<std::pair<std::string, Mask>> masks_;
};

// 8-bit grayscale, non-interlaced PNG (what export.py writes).
bool decode_gray_png(const unsigned char* data, size_t len, Mask& out);

}  // namespace lpm
