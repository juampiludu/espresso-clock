// SPDX-License-Identifier: MIT
#include "colorscience.h"

#include <QtMath>
#include <algorithm>
#include <array>
#include <cmath>

namespace ColorScience {

namespace {
double toLinear(double v)
{
    return v <= 0.04045 ? v / 12.92 : std::pow((v + 0.055) / 1.055, 2.4);
}

double fromLinear(double v)
{
    v = std::clamp(v, 0.0, 1.0);
    return v <= 0.0031308 ? 12.92 * v : 1.055 * std::pow(v, 1 / 2.4) - 0.055;
}
} // namespace

Oklch toOklch(const QColor &color)
{
    const QColor c = color.toRgb();
    const double r = toLinear(c.redF());
    const double g = toLinear(c.greenF());
    const double b = toLinear(c.blueF());
    const double l = std::cbrt(0.4122214708 * r + 0.5363325363 * g + 0.0514459929 * b);
    const double m = std::cbrt(0.2119034982 * r + 0.6806995451 * g + 0.1073969566 * b);
    const double s = std::cbrt(0.0883024619 * r + 0.2817188376 * g + 0.6299787005 * b);
    const double L = 0.2104542553 * l + 0.7936177850 * m - 0.0040720468 * s;
    const double A = 1.9779984951 * l - 2.4285922050 * m + 0.4505937099 * s;
    const double B = 0.0259040371 * l + 0.7827717662 * m - 0.8086757660 * s;
    double h = qRadiansToDegrees(std::atan2(B, A));
    if (h < 0)
        h += 360;
    return {L, std::hypot(A, B), h};
}

namespace {
struct LinearRgb {
    double r, g, b;
};

LinearRgb toLinearRgb(const Oklch &color)
{
    const double A = color.C * std::cos(qDegreesToRadians(color.h));
    const double B = color.C * std::sin(qDegreesToRadians(color.h));
    const double l = std::pow(color.L + 0.3963377774 * A + 0.2158037573 * B, 3);
    const double m = std::pow(color.L - 0.1055613458 * A - 0.0638541728 * B, 3);
    const double s = std::pow(color.L - 0.0894841775 * A - 1.2914855480 * B, 3);
    return {4.0767416621 * l - 3.3077115913 * m + 0.2309699292 * s,
            -1.2684380046 * l + 2.6097574011 * m - 0.3413193965 * s,
            -0.0041960863 * l - 0.7034186147 * m + 1.7076147010 * s};
}

QColor encode(const LinearRgb &c)
{
    return QColor::fromRgbF(float(fromLinear(c.r)), float(fromLinear(c.g)), float(fromLinear(c.b)));
}
} // namespace

QColor fromOklch(const Oklch &color)
{
    return encode(toLinearRgb(color));
}

QColor fromOklchInGamut(const Oklch &color)
{
    constexpr double kSlack = 0.0005;
    const auto fits = [](double v) { return v >= -kSlack && v <= 1 + kSlack; };
    for (double c = color.C; c > 0; c -= 0.002) {
        const LinearRgb rgb = toLinearRgb({color.L, c, color.h});
        if (fits(rgb.r) && fits(rgb.g) && fits(rgb.b))
            return encode(rgb);
    }
    return encode(toLinearRgb({color.L, 0, color.h}));
}

QColor tertiary(const QColor &accent)
{
    const Oklch a = toOklch(accent);
    return fromOklchInGamut({0.74, std::clamp(a.C, 0.02, 0.09), std::fmod(a.h + 60, 360)});
}

double luminance(const QColor &color)
{
    const QColor c = color.toRgb();
    return 0.2126 * toLinear(c.redF()) + 0.7152 * toLinear(c.greenF())
           + 0.0722 * toLinear(c.blueF());
}

double contrast(const QColor &a, const QColor &b)
{
    const double x = luminance(a);
    const double y = luminance(b);
    return (std::max(x, y) + 0.05) / (std::min(x, y) + 0.05);
}

double hueDistance(double a, double b)
{
    const double d = std::fmod(std::abs(a - b), 360.0);
    return std::min(d, 360.0 - d);
}

QColor dominantColor(const QImage &image)
{
    if (image.isNull())
        return {};
    // A thumbnail is plenty for a vote and keeps this fast on the tablet.
    const QImage small = image.scaled(48, 28, Qt::IgnoreAspectRatio, Qt::SmoothTransformation)
                             .convertToFormat(QImage::Format_RGB32);
    constexpr int kBuckets = 36;
    std::array<double, kBuckets> weight{};
    std::array<double, kBuckets> sinSum{};
    std::array<double, kBuckets> cosSum{};
    int colorful = 0;
    for (int y = 0; y < small.height(); ++y) {
        const auto *line = reinterpret_cast<const QRgb *>(small.constScanLine(y));
        for (int x = 0; x < small.width(); ++x) {
            const Oklch c = toOklch(QColor::fromRgb(line[x]));
            if (c.L < 0.15 || c.L > 0.95 || c.C < 0.04)
                continue;
            const int bucket = int(c.h / 10) % kBuckets;
            const double rad = qDegreesToRadians(c.h);
            weight[bucket] += c.C;
            sinSum[bucket] += c.C * std::sin(rad);
            cosSum[bucket] += c.C * std::cos(rad);
            ++colorful;
        }
    }
    if (colorful < small.width() * small.height() / 20)
        return {};

    int best = 0;
    double bestWeight = -1;
    for (int i = 0; i < kBuckets; ++i) {
        const double w = weight[(i + kBuckets - 1) % kBuckets] + weight[i] + weight[(i + 1) % kBuckets];
        if (w > bestWeight) {
            bestWeight = w;
            best = i;
        }
    }
    double s = 0;
    double c = 0;
    for (int i : {best - 1, best, best + 1}) {
        s += sinSum[(i + kBuckets) % kBuckets];
        c += cosSum[(i + kBuckets) % kBuckets];
    }
    double hue = qRadiansToDegrees(std::atan2(s, c));
    if (hue < 0)
        hue += 360;
    // Only the hue matters downstream; show it as a medium, clearly colored tone.
    return fromOklch({0.65, 0.12, hue});
}

} // namespace ColorScience
