// SPDX-License-Identifier: MIT
#include "photorender.h"

#include "colorscience.h"
#include "frost.h"

#include <QBuffer>
#include <QColorSpace>
#include <QImageReader>
#include <QPainter>

#include <algorithm>
#include <cmath>
#include <vector>

namespace PhotoRender {

namespace {
double saneValue(double v, double lo, double hi, double fallback)
{
    return std::isfinite(v) ? std::clamp(v, lo, hi) : fallback;
}

QImage fail(QString *error, const QString &why)
{
    if (error)
        *error = why;
    return {};
}

// sRGB transfer curve (as in ColorScience, for grey levels).
double encoded(double linear)
{
    return linear <= 0.0031308 ? 12.92 * linear : 1.055 * std::pow(linear, 1 / 2.4) - 0.055;
}
} // namespace

Crop Crop::sane() const
{
    return {saneValue(x, 0, 1, 0.5), saneValue(y, 0, 1, 0.5), saneValue(zoom, 1, kMaxZoom, 1)};
}

QRect cropRect(const QSize &photo, const QSize &out, const Crop &crop)
{
    if (photo.isEmpty() || out.isEmpty())
        return {};
    const Crop c = crop.sane();
    const double aspect = double(out.width()) / out.height();
    const double width = std::min(double(photo.width()), photo.height() * aspect) / c.zoom;
    const int w = std::clamp(int(std::lround(width)), 1, photo.width());
    const int h = std::clamp(int(std::lround(width / aspect)), 1, photo.height());
    return {int(std::lround((photo.width() - w) * c.x)), int(std::lround((photo.height() - h) * c.y)), w, h};
}

QImage decode(const QByteArray &file, QString *error)
{
    QBuffer buffer;
    buffer.setData(file);
    buffer.open(QIODevice::ReadOnly);
    QImageReader reader(&buffer);
    reader.setAutoTransform(true);

    const QSize full = reader.size();
    if (!full.isValid() || full.isEmpty())
        return fail(error, QStringLiteral("not a picture"));
    const bool shrinksWhileDecoding = reader.format() == "jpeg";
    if (!shrinksWhileDecoding && qint64(full.width()) * full.height() * 4 > kMaxDecodedBytes)
        return fail(error, QStringLiteral("too many pixels"));
    if (std::max(full.width(), full.height()) > kSourceSide)
        reader.setScaledSize(full.scaled(kSourceSide, kSourceSide, Qt::KeepAspectRatio).expandedTo({1, 1}));

    QImage image = reader.read();
    if (image.isNull())
        return fail(error, reader.errorString());

    // Phones save photos in wider color spaces (Display P3); the panel is sRGB.
    const QColorSpace srgb(QColorSpace::SRgb);
    if (image.colorSpace().isValid() && image.colorSpace() != srgb) {
        const QImage converted = image.convertedToColorSpace(srgb);
        if (!converted.isNull())
            image = converted;
    }
    if (image.hasAlphaChannel()) { // transparent areas show black
        QImage opaque(image.size(), QImage::Format_RGB32);
        opaque.fill(Qt::black);
        QPainter(&opaque).drawImage(0, 0, image);
        image = opaque;
    }
    image = image.convertToFormat(QImage::Format_RGB32);
    image.setColorSpace({});
    return image;
}

double scrimFor(const QImage &screen)
{
    if (screen.isNull())
        return 0;
    // The digits and the date, as ClockPage places them on the 1024x600 screen.
    const double sx = screen.width() / 1024.0;
    const double sy = screen.height() / 600.0;
    const QRect clock(int(75 * sx), int(100 * sy), int(874 * sx), int(270 * sy));
    const QImage area = screen.copy(clock)
                            .scaled(96, 30, Qt::IgnoreAspectRatio, Qt::SmoothTransformation)
                            .convertToFormat(QImage::Format_RGB32);
    std::vector<double> light;
    light.reserve(size_t(area.width()) * size_t(area.height()));
    for (int y = 0; y < area.height(); ++y) {
        const auto *line = reinterpret_cast<const QRgb *>(area.constScanLine(y));
        for (int x = 0; x < area.width(); ++x)
            light.push_back(ColorScience::luminance(QColor::fromRgb(line[x])));
    }
    const auto p90 = light.begin() + qsizetype(light.size() * 9 / 10);
    std::nth_element(light.begin(), p90, light.end());

    // The brightest background the clock still stands out from, then the
    // opacity that brings a grey this bright down to it. The GPU blends the
    // encoded values, not the linear ones.
    const double target = encoded((kInkLuminance + 0.05) / kClockContrast - 0.05);
    const double shade = encoded(kShadeLuminance);
    const double bare = encoded(*p90);
    const double photo = bare + (shade - bare) * kGradient;
    if (photo <= target)
        return 0;
    return std::min(kMaxScrim, (photo - target) / (photo - shade));
}

Rendered render(const QImage &source, const Crop &crop)
{
    if (source.isNull())
        return {};
    Rendered r;
    r.screen = source.copy(cropRect(source.size(), kScreen, crop))
                   .scaled(kScreen, Qt::IgnoreAspectRatio, Qt::SmoothTransformation)
                   .convertToFormat(QImage::Format_RGB32);
    r.thumb = r.screen.scaled(kThumb, Qt::IgnoreAspectRatio, Qt::SmoothTransformation);
    r.frost = Frost::blurred(r.screen, kScreen);
    // Eight bits per channel, as it is stored: QColor computes with sixteen.
    if (const QColor color = ColorScience::dominantColor(r.screen); color.isValid())
        r.dominant = QColor::fromRgb(color.rgb());
    r.scrim = scrimFor(r.screen);
    return r;
}

} // namespace PhotoRender
