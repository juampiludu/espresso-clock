// SPDX-License-Identifier: MIT
#pragma once

#include <QImage>
#include <QQuickImageProvider>
#include <QSize>
#include <QString>

// Serves a "frosted glass" copy of a photo: blurred so much that only its
// colors and light are left, for the backdrop of every page but the clock.
//
// QML asks for "image://frost/<percent-encoded local path>" with a sourceSize
// (the screen). The work runs once per photo and size, on Qt's image loading
// thread when the Image is asynchronous, and Qt caches the result as a normal
// texture: drawing it costs the GPU the same as drawing the sharp photo.
class FrostProvider : public QQuickImageProvider
{
public:
    FrostProvider();

    QImage requestImage(const QString &id, QSize *size, const QSize &requestedSize) override;

    // Pure helper, unit tested. Crops `photo` to the aspect of `out` (like
    // PreserveAspectCrop), blurs it and returns an opaque image of size `out`.
    //
    // How: the photo is shrunk to kWorkWidth pixels wide, blurred there with
    // three box-blur passes per axis (three boxes in a row approach a Gaussian,
    // and each pass costs the same whatever the radius, thanks to a running
    // sum), then scaled up to `out`. A Gaussian keeps no detail finer than its
    // radius, so the smooth upscale adds no visible blockiness. Last, a fine
    // grain (dithering) breaks the smooth gradients' banding.
    static QImage frost(const QImage &photo, const QSize &out);

    static constexpr int kWorkWidth = 256;
    // In work pixels. Three passes of radius 10 equal a Gaussian of sigma
    // ~10.5, i.e. ~42 px on the 1024 px wide screen: shapes are gone.
    static constexpr int kRadius = 10;
    // Grain peak, in levels of 255. Triangular noise must span one step of the
    // output to hide it: a 6-bit panel (or a 16-bit framebuffer's green) steps
    // every 4 levels, and the scrim drawn over the photo (Theme.scrim, 38 %
    // opaque) shrinks the grain to 62 %: 4 / 0.62 ~ 6.5.
    static constexpr int kGrain = 6;
};
