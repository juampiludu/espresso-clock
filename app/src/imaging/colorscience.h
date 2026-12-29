// SPDX-License-Identifier: MIT
#pragma once

#include <QColor>
#include <QImage>

// Color math shared by the wallpaper backend and the design system.
//
// OKLCH (Björn Ottosson's OKLab in polar form) describes a color the way we see
// it: L is lightness (0..1), C is chroma, how colorful it is (0 = grey, ~0.3 =
// neon), and h is the hue angle in degrees. Equal steps look like equal
// changes, which plain RGB does not give. Spec: https://bottosson.github.io/posts/oklab/
namespace ColorScience {

struct Oklch {
    double L = 0;
    double C = 0;
    double h = 0; // degrees, 0..360
};

Oklch toOklch(const QColor &color);
// Back to sRGB; channels outside the gamut are clipped.
QColor fromOklch(const Oklch &color);
// Back to sRGB keeping L and h: the chroma is lowered until the color fits
// the gamut (clipping instead would shift the hue and the lightness).
QColor fromOklchInGamut(const Oklch &color);

// The palette's second color, for slider fills (canvas "Slider: color
// secundario", user 2026-12-25: One UI paints them in another hue than the
// accent). Material's tertiary: the accent's hue plus 60 degrees, a little
// darker and calmer (L 0.74, C at most 0.09, at least 0.02 so Grafito keeps
// a trace of color).
QColor tertiary(const QColor &accent);

// Relative luminance and contrast ratio as defined by WCAG 2.x (1..21).
double luminance(const QColor &color);
double contrast(const QColor &a, const QColor &b);

// Shortest distance between two hue angles, 0..180.
double hueDistance(double a, double b);

// The photo's dominant color, by hue. Pixels that are nearly grey, black or
// white are ignored; each remaining pixel votes for its 10° hue bucket with
// its chroma, so a small vivid area counts more than a large dull one. The
// winning bucket and its two neighbours give the hue. Returns an invalid
// QColor when less than 5 % of the image has any color.
QColor dominantColor(const QImage &image);

} // namespace ColorScience
