// SPDX-License-Identifier: MIT
#pragma once

#include <QImage>
#include <QSize>

// The "frosted glass" copy of a photo: blurred so much that only its colors and
// light are left, for the backdrop of every page but the clock.
//
// It comes in two steps, so the expensive one runs once per photo and its small
// result can be stored: blurred() when the photo is imported, finished() when
// it is about to be shown.
namespace Frost {

inline constexpr int kWorkWidth = 256;
// In work pixels. Three passes of radius 10 equal a Gaussian of sigma ~10.5,
// i.e. ~42 px on the 1024 px wide screen: shapes are gone.
inline constexpr int kRadius = 10;
// Grain peak, in levels of 255. Triangular noise must span one step of the
// output to hide it: a 6-bit panel (or a 16-bit framebuffer's green) steps
// every 4 levels, and the scrim drawn over the photo (Theme.scrim, 38 %
// opaque) shrinks the grain to 62 %: 4 / 0.62 ~ 6.5.
inline constexpr int kGrain = 6;

// Crops `photo` to the aspect of `out` (like PreserveAspectCrop), shrinks it to
// kWorkWidth pixels wide and blurs it there with three box-blur passes per axis
// (three boxes in a row approach a Gaussian, and each pass costs the same
// whatever the radius, thanks to a running sum).
QImage blurred(const QImage &photo, const QSize &out);

// Scales a blurred() image up to `out`. A Gaussian keeps no detail finer than
// its radius, so the smooth upscale adds no visible blockiness. Then a fine
// grain (dithering) breaks the smooth gradients' banding.
QImage finished(const QImage &small, const QSize &out);

} // namespace Frost
