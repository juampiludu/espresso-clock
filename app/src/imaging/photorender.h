// SPDX-License-Identifier: MIT
#pragma once

#include <QByteArray>
#include <QColor>
#include <QImage>
#include <QRect>
#include <QSize>
#include <QString>

// Turns a photo of any size into what the clock needs to show it. Pure
// functions: no files and no state (PhotoStore keeps the results).
namespace PhotoRender {

inline constexpr QSize kScreen{1024, 600};
inline constexpr QSize kThumb{320, 188};
// The kept source: enough to crop and zoom again without a new upload.
inline constexpr int kSourceSide = 2048;
// Pictures whose format cannot shrink while decoding (PNG) are refused above
// this many decoded bytes: the tablet has 1 GB of RAM in all.
inline constexpr qint64 kMaxDecodedBytes = 128 * 1024 * 1024;
inline constexpr double kMaxZoom = 3;

// Which part of the photo is shown: a frame with the screen's shape. x and y
// place it along the photo's spare width and height (0 = left/top, 1 =
// right/bottom); zoom 1 is the largest frame that fits. The web page's
// "Ajustar" uses the same numbers.
struct Crop {
    double x = 0.5;
    double y = 0.5;
    double zoom = 1;

    // Every field inside its range; anything that is not a number: the default.
    Crop sane() const;
    bool operator==(const Crop &o) const { return x == o.x && y == o.y && zoom == o.zoom; }
};

QRect cropRect(const QSize &photo, const QSize &out, const Crop &crop);

// Decodes an uploaded file: turned upright (EXIF), in sRGB, opaque, and with
// its long side at most kSourceSide. JPEGs shrink while they decode, so a
// 12 MP photo never exists whole in memory. Null, with `error` set, when the
// bytes are not a picture we can read.
QImage decode(const QByteArray &file, QString *error = nullptr);

struct Rendered {
    QImage screen;    // kScreen, sharp: the clock page
    QImage thumb;     // kThumb: grids
    QImage frost;     // Frost::blurred(): small; Frost::finished() scales it up
    QColor dominant;  // ColorScience::dominantColor of what is shown; may be invalid
    double scrim = 0; // see scrimFor()
};
Rendered render(const QImage &source, const Crop &crop);

// Extra flat darkening (0..kMaxScrim) the photo needs behind the clock, on top
// of the clock page's fixed gradient. It looks only at the area the digits and
// the date cover, and takes the 90th percentile of its luminance, so a small
// bright spot (the sun, a lamp) does not darken a whole photo.
//
// Stored as a number and not baked into the image: the scrim's tint is the
// palette's, and the palette can change.
double scrimFor(const QImage &screen);

inline constexpr double kMaxScrim = 0.5;
// What scrimFor() assumes about the palettes; tst_ui checks that it holds.
inline constexpr double kInkLuminance = 0.5;    // the darkest accent is brighter
inline constexpr double kShadeLuminance = 0.035; // the lightest deep tone is darker
// How much the clock page's gradient (Backdrop.qml) already darkens the photo
// behind the clock: 8 % to 20 % over most of it, more at the top.
inline constexpr double kGradient = 0.15;
// Clock against photo, gradient included. Below WCAG's 3:1 for large text on
// purpose: the digits are 280 px, black weight and have a shadow. Asking for
// 2:1 and ignoring the gradient dulled photos on which the clock read well.
inline constexpr double kClockContrast = 1.5;

} // namespace PhotoRender
