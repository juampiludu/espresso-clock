#include "assets.h"

#include "lpm_assets_png.h"

#include <cstdio>
#include <cstdlib>
#include <cstring>

#include <zlib.h>

namespace lpm {

namespace {

struct Entry {
    const char* name;
    const unsigned char* png;
    const size_t* len;
    int w, h, x, y, advance, line_height;
};

#define ASSET(n, w, h, x, y, adv, lh) {#n, png_##n, &png_##n##_len, w, h, x, y, adv, lh},
const Entry kEntries[] = {
#include "assets.inc"
};
#undef ASSET

uint32_t be32(const unsigned char* p)
{
    return (uint32_t(p[0]) << 24) | (uint32_t(p[1]) << 16) | (uint32_t(p[2]) << 8) | p[3];
}

int paeth(int a, int b, int c)
{
    const int p = a + b - c, pa = std::abs(p - a), pb = std::abs(p - b), pc = std::abs(p - c);
    return pa <= pb && pa <= pc ? a : (pb <= pc ? b : c);
}

}  // namespace

bool decode_gray_png(const unsigned char* d, size_t len, Mask& out)
{
    static const unsigned char sig[8] = {0x89, 'P', 'N', 'G', '\r', '\n', 0x1a, '\n'};
    if (len < 8 || std::memcmp(d, sig, 8) != 0)
        return false;
    std::vector<unsigned char> idat;
    int w = 0, h = 0;
    for (size_t i = 8; i + 12 <= len;) {
        const uint32_t n = be32(d + i);
        const unsigned char* type = d + i + 4;
        const unsigned char* body = d + i + 8;
        if (i + 12 + n > len)
            return false;
        if (!std::memcmp(type, "IHDR", 4)) {
            w = int(be32(body));
            h = int(be32(body + 4));
            // bit depth 8, color type 0 (gray), no interlace
            if (n < 13 || body[8] != 8 || body[9] != 0 || body[12] != 0)
                return false;
        } else if (!std::memcmp(type, "IDAT", 4)) {
            idat.insert(idat.end(), body, body + n);
        } else if (!std::memcmp(type, "IEND", 4)) {
            break;
        }
        i += 12 + n;
    }
    if (w <= 0 || h <= 0)
        return false;
    std::vector<unsigned char> raw(size_t(h) * (w + 1));
    uLongf raw_len = raw.size();
    if (uncompress(raw.data(), &raw_len, idat.data(), idat.size()) != Z_OK ||
        raw_len != raw.size())
        return false;
    out.w = w;
    out.h = h;
    out.a.assign(size_t(w) * h, 0);
    for (int y = 0; y < h; y++) {
        const unsigned char filter = raw[size_t(y) * (w + 1)];
        const unsigned char* src = &raw[size_t(y) * (w + 1) + 1];
        uint8_t* row = &out.a[size_t(y) * w];
        const uint8_t* up = y ? &out.a[size_t(y - 1) * w] : nullptr;
        for (int x = 0; x < w; x++) {
            const int a = x ? row[x - 1] : 0, b = up ? up[x] : 0, c = (x && up) ? up[x - 1] : 0;
            int v = src[x];
            switch (filter) {
            case 0: break;
            case 1: v += a; break;
            case 2: v += b; break;
            case 3: v += (a + b) / 2; break;
            case 4: v += paeth(a, b, c); break;
            default: return false;
            }
            row[x] = uint8_t(v);
        }
    }
    return true;
}

bool Assets::load()
{
    for (const Entry& e : kEntries) {
        Mask m;
        if (!decode_gray_png(e.png, *e.len, m) || m.w != e.w || m.h != e.h) {
            std::fprintf(stderr, "assets: %s does not decode\n", e.name);
            return false;
        }
        m.x = e.x;
        m.y = e.y;
        m.advance = e.advance;
        m.line_height = e.line_height;
        masks_.emplace_back(e.name, std::move(m));
    }
    return true;
}

const Mask& Assets::get(const std::string& name) const
{
    static const Mask empty;
    for (const auto& [n, m] : masks_)
        if (n == name)
            return m;
    return empty;
}

int Assets::percent_dy() const
{
    return PERCENT_DY;
}

}  // namespace lpm
