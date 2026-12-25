// SPDX-License-Identifier: MIT
#include "frostprovider.h"

#include <QImageReader>
#include <QUrl>

#include <algorithm>
#include <vector>

namespace {

// One box-blur pass over `n` pixels spaced `stride` apart, from `in` to `out`.
// Edges repeat the border pixel. Each channel keeps a running sum over the
// window [i - r, i + r]: add the pixel entering, drop the one leaving.
void boxPass(const QRgb *in, QRgb *out, int n, int stride, int r)
{
    const auto at = [&](int i) { return in[std::clamp(i, 0, n - 1) * stride]; };
    const int width = 2 * r + 1;
    int sr = 0, sg = 0, sb = 0;
    for (int j = -r; j <= r; ++j) {
        const QRgb p = at(j);
        sr += qRed(p);
        sg += qGreen(p);
        sb += qBlue(p);
    }
    for (int i = 0; i < n; ++i) {
        out[i * stride] = qRgb(sr / width, sg / width, sb / width);
        const QRgb add = at(i + r + 1);
        const QRgb drop = at(i - r);
        sr += qRed(add) - qRed(drop);
        sg += qGreen(add) - qGreen(drop);
        sb += qBlue(add) - qBlue(drop);
    }
}

// Three passes along each row, then three along each column.
void gaussianish(QImage &img, int r)
{
    const int w = img.width();
    const int h = img.height();
    auto *px = reinterpret_cast<QRgb *>(img.bits());
    std::vector<QRgb> tmp(size_t(w) * size_t(h));
    for (int pass = 0; pass < 3; ++pass) {
        for (int y = 0; y < h; ++y)
            boxPass(px + y * w, tmp.data() + y * w, w, 1, r);
        for (int x = 0; x < w; ++x)
            boxPass(tmp.data() + x, px + x, h, w, r);
    }
}

// A cheap, fixed pseudo-random number per pixel (integer hash).
quint32 hash(quint32 x, quint32 y)
{
    quint32 h = x * 374761393u + y * 668265263u;
    h = (h ^ (h >> 13)) * 1274126177u;
    return h ^ (h >> 16);
}

} // namespace

FrostProvider::FrostProvider()
    : QQuickImageProvider(QQuickImageProvider::Image)
{
}

QImage FrostProvider::frost(const QImage &photo, const QSize &out)
{
    if (photo.isNull() || out.isEmpty())
        return {};

    // Crop to the output's aspect at the work size.
    const QSize work(kWorkWidth, std::max(1, kWorkWidth * out.height() / out.width()));
    const QImage covering = photo.scaled(work, Qt::KeepAspectRatioByExpanding, Qt::SmoothTransformation);
    QImage img = covering
                     .copy((covering.width() - work.width()) / 2,
                           (covering.height() - work.height()) / 2,
                           work.width(), work.height())
                     .convertToFormat(QImage::Format_RGB32);

    gaussianish(img, kRadius);

    QImage big = img.scaled(out, Qt::IgnoreAspectRatio, Qt::SmoothTransformation)
                     .convertToFormat(QImage::Format_RGB32);

    // Dithering: add the same small offset to the three channels of a pixel,
    // triangular between -kGrain and +kGrain levels (the sum of two uniform
    // numbers, so small offsets are the common ones), so it reads as a fine
    // grain and not as colored speckles.
    for (int y = 0; y < big.height(); ++y) {
        auto *line = reinterpret_cast<QRgb *>(big.scanLine(y));
        for (int x = 0; x < big.width(); ++x) {
            const quint32 h = hash(quint32(x), quint32(y));
            const int sum = int(h & 0xff) + int((h >> 8) & 0xff) - 255; // -255..255
            const int n = (sum * kGrain + (sum < 0 ? -127 : 127)) / 255; // rounded
            const QRgb p = line[x];
            line[x] = qRgb(std::clamp(qRed(p) + n, 0, 255),
                           std::clamp(qGreen(p) + n, 0, 255),
                           std::clamp(qBlue(p) + n, 0, 255));
        }
    }
    return big;
}

QImage FrostProvider::requestImage(const QString &id, QSize *size, const QSize &requestedSize)
{
    const QSize out = requestedSize.isValid() && !requestedSize.isEmpty() ? requestedSize : QSize(1024, 600);

    // Decode straight to about twice the work size: JPEG decoders shrink by
    // 1/2, 1/4 or 1/8 while decoding, which is far cheaper than a full decode.
    QImageReader reader(QUrl::fromPercentEncoding(id.toUtf8()));
    reader.setAutoTransform(true);
    const QSize full = reader.size();
    if (full.isValid())
        reader.setScaledSize(full.scaled(QSize(2 * kWorkWidth, 2 * kWorkWidth), Qt::KeepAspectRatioByExpanding)
                                 .boundedTo(full));
    const QImage result = frost(reader.read(), out);
    if (size)
        *size = result.size();
    return result;
}
