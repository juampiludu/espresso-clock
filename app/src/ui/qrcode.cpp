// SPDX-License-Identifier: MIT
#include "qrcode.h"

#include <algorithm>
#include <array>
#include <cstdlib>

namespace {
struct Version {
    int side;       // modules
    int data;       // bytes of data (level M)
    int correction; // bytes of error correction
    int alignment;  // center of the alignment pattern, 0: none
};
constexpr std::array<Version, 3> kVersions{{{21, 16, 10, 0}, {25, 28, 16, 18}, {29, 44, 26, 22}}};

const Version *versionFor(const QByteArray &text)
{
    // Besides the text: 4 bits of mode and 8 of length, so 2 bytes.
    for (const Version &v : kVersions)
        if (!text.isEmpty() && text.size() + 2 <= v.data)
            return &v;
    return nullptr;
}

// Product in GF(256) with the QR polynomial x^8 + x^4 + x^3 + x^2 + 1.
quint8 multiply(quint8 a, quint8 b)
{
    int product = 0;
    for (int bit = 7; bit >= 0; --bit) {
        product = (product << 1) ^ ((product >> 7) * 0x11D);
        product ^= ((b >> bit) & 1) * a;
    }
    return quint8(product);
}

// Mode (bytes), length, text, and padding up to the capacity.
QByteArray dataBytes(const QByteArray &text, int capacity)
{
    // Everything is shifted by the 4 bits of the mode, so each byte takes half
    // of one value and half of the next.
    QByteArray values;
    values.append(char(text.size()));
    values.append(text);
    QByteArray out;
    int carry = 0x4; // mode: bytes
    for (const char c : values) {
        out.append(char(carry << 4 | quint8(c) >> 4));
        carry = quint8(c) & 0xF;
    }
    out.append(char(carry << 4)); // and the terminator, 0000
    for (int i = 0; out.size() < capacity; ++i)
        out.append(char(i % 2 ? 0x11 : 0xEC));
    return out;
}

bool masked(int mask, int x, int y)
{
    switch (mask) {
    case 0: return (x + y) % 2 == 0;
    case 1: return y % 2 == 0;
    case 2: return x % 3 == 0;
    case 3: return (x + y) % 3 == 0;
    case 4: return (y / 2 + x / 3) % 2 == 0;
    case 5: return x * y % 2 + x * y % 3 == 0;
    case 6: return (x * y % 2 + x * y % 3) % 2 == 0;
    default: return ((x + y) % 2 + x * y % 3) % 2 == 0;
    }
}

// The modules, and which of them are fixed patterns (not data).
class Grid
{
public:
    explicit Grid(int side) : m_side(side), m_dark(side * side), m_fixed(side * side) {}

    int side() const { return m_side; }
    bool dark(int x, int y) const { return m_dark[at(x, y)]; }
    bool fixed(int x, int y) const { return m_fixed[at(x, y)]; }
    void set(int x, int y, bool dark) { m_dark[at(x, y)] = dark; }
    void fix(int x, int y, bool dark)
    {
        set(x, y, dark);
        m_fixed[at(x, y)] = true;
    }
    // Square rings around a center: finder and alignment patterns.
    void fixRings(int cx, int cy, int radius, bool finder)
    {
        for (int dy = -radius; dy <= radius; ++dy) {
            for (int dx = -radius; dx <= radius; ++dx) {
                const int x = cx + dx, y = cy + dy, ring = std::max(std::abs(dx), std::abs(dy));
                if (x >= 0 && y >= 0 && x < m_side && y < m_side)
                    fix(x, y, finder ? ring != 2 && ring != 4 : ring != 1);
            }
        }
    }

private:
    int at(int x, int y) const { return y * m_side + x; }
    int m_side;
    QList<bool> m_dark;
    QList<bool> m_fixed;
};

// 15 bits that say the correction level (M: 00) and the mask, twice, with a
// BCH code of their own.
void placeFormat(Grid &grid, int mask)
{
    int rest = mask;
    for (int i = 0; i < 10; ++i)
        rest = (rest << 1) ^ ((rest >> 9) * 0x537);
    const int bits = (mask << 10 | rest) ^ 0x5412;
    const auto bit = [bits](int i) { return (bits >> i & 1) != 0; };
    const int side = grid.side();

    // Around the top left finder...
    for (int i = 0; i <= 5; ++i)
        grid.fix(8, i, bit(i));
    grid.fix(8, 7, bit(6));
    grid.fix(8, 8, bit(7));
    grid.fix(7, 8, bit(8));
    for (int i = 9; i < 15; ++i)
        grid.fix(14 - i, 8, bit(i));
    // ...and split between the other two.
    for (int i = 0; i < 8; ++i)
        grid.fix(side - 1 - i, 8, bit(i));
    for (int i = 8; i < 15; ++i)
        grid.fix(8, side - 15 + i, bit(i));
    grid.fix(8, side - 8, true); // always dark
}

// The data goes up and down in columns two modules wide, from the right, and
// skips the fixed patterns.
void placeData(Grid &grid, const QByteArray &bytes)
{
    const int side = grid.side();
    int i = 0;
    for (int right = side - 1; right >= 1; right -= 2) {
        if (right == 6) // the vertical timing pattern
            right = 5;
        const bool up = ((right + 1) & 2) == 0;
        for (int step = 0; step < side; ++step) {
            const int y = up ? side - 1 - step : step;
            for (int x = right; x >= right - 1; --x) {
                if (grid.fixed(x, y))
                    continue;
                // The few modules left over at the end stay light.
                if (i < bytes.size() * 8)
                    grid.set(x, y, quint8(bytes[i / 8]) >> (7 - i % 8) & 1);
                ++i;
            }
        }
    }
}
} // namespace

QByteArray QrCode::correction(const QByteArray &data, int count)
{
    // The generator polynomial (x - 1)(x - 2)(x - 4)..., without its first 1.
    QByteArray generator(count, '\0');
    generator[count - 1] = 1;
    quint8 root = 1;
    for (int i = 0; i < count; ++i) {
        for (int j = 0; j < count; ++j) {
            generator[j] = char(multiply(quint8(generator[j]), root));
            if (j + 1 < count)
                generator[j] = char(generator[j] ^ generator[j + 1]);
        }
        root = multiply(root, 2);
    }
    // The remainder of dividing the data by it.
    QByteArray rest(count, '\0');
    for (const char byte : data) {
        const quint8 factor = quint8(byte ^ rest[0]);
        rest = rest.mid(1) + '\0';
        for (int j = 0; j < count; ++j)
            rest[j] = char(rest[j] ^ multiply(quint8(generator[j]), factor));
    }
    return rest;
}

QImage QrCode::encodeWithMask(const QByteArray &text, int mask)
{
    const Version *version = versionFor(text);
    if (!version)
        return {};
    const int side = version->side;
    Grid grid(side);
    for (int i = 0; i < side; ++i) { // timing patterns, under the finders
        grid.fix(6, i, i % 2 == 0);
        grid.fix(i, 6, i % 2 == 0);
    }
    grid.fixRings(3, 3, 4, true);
    grid.fixRings(side - 4, 3, 4, true);
    grid.fixRings(3, side - 4, 4, true);
    if (version->alignment)
        grid.fixRings(version->alignment, version->alignment, 2, false);
    placeFormat(grid, mask);

    const QByteArray data = dataBytes(text, version->data);
    placeData(grid, data + correction(data, version->correction));

    QImage image(side, side, QImage::Format_Grayscale8);
    for (int y = 0; y < side; ++y)
        for (int x = 0; x < side; ++x)
            image.scanLine(y)[x] = grid.dark(x, y) != (!grid.fixed(x, y) && masked(mask, x, y)) ? 0 : 255;
    return image;
}

int QrCode::penalty(const QImage &code)
{
    const int side = code.width();
    const auto dark = [&code](int x, int y) { return code.constScanLine(y)[x] == 0; };
    int score = 0, total = 0;

    for (int line = 0; line < side; ++line) {
        for (const bool row : {true, false}) {
            const auto at = [&](int i) { return row ? dark(i, line) : dark(line, i); };
            // Runs of five or more of the same color.
            for (int start = 0, i = 1; i <= side; ++i) {
                if (i < side && at(i) == at(start))
                    continue;
                if (i - start >= 5)
                    score += i - start - 2;
                start = i;
            }
            // What looks like a finder: 1011101 with four light on one side.
            for (int i = 0; i + 11 <= side; ++i) {
                int bits = 0;
                for (int j = 0; j < 11; ++j)
                    bits = bits << 1 | int(at(i + j));
                if (bits == 0b10111010000 || bits == 0b00001011101)
                    score += 40;
            }
        }
    }
    for (int y = 0; y < side; ++y) {
        for (int x = 0; x < side; ++x) {
            total += dark(x, y);
            // Squares of 2x2 of the same color.
            if (x + 1 < side && y + 1 < side && dark(x, y) == dark(x + 1, y) && dark(x, y) == dark(x, y + 1)
                && dark(x, y) == dark(x + 1, y + 1))
                score += 3;
        }
    }
    // How far from half dark, in steps of 5 %.
    return score + std::abs(total * 20 - side * side * 10) / (side * side) * 10;
}

QImage QrCode::encode(const QByteArray &text)
{
    QImage best;
    int lowest = 0;
    for (int mask = 0; mask < 8; ++mask) {
        const QImage code = encodeWithMask(text, mask);
        if (code.isNull())
            return {};
        const int score = penalty(code);
        if (best.isNull() || score < lowest) {
            best = code;
            lowest = score;
        }
    }
    return best;
}
