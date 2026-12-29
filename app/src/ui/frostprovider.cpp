// SPDX-License-Identifier: MIT
#include "frostprovider.h"

#include "frost.h"

#include <QImageReader>
#include <QUrl>

FrostProvider::FrostProvider()
    : QQuickImageProvider(QQuickImageProvider::Image)
{
}

QImage FrostProvider::requestImage(const QString &id, QSize *size, const QSize &requestedSize)
{
    const QSize out = requestedSize.isValid() && !requestedSize.isEmpty() ? requestedSize : QSize(1024, 600);

    const QString path = QUrl::fromPercentEncoding(id.section(QLatin1Char('/'), 1).toUtf8());
    if (id.startsWith(QLatin1String("ready/"))) {
        const QImage result = Frost::finished(QImage(path), out);
        if (size)
            *size = result.size();
        return result;
    }

    // Decode straight to about twice the work size: JPEG decoders shrink by
    // 1/2, 1/4 or 1/8 while decoding, which is far cheaper than a full decode.
    QImageReader reader(path);
    reader.setAutoTransform(true);
    const QSize full = reader.size();
    if (full.isValid())
        reader.setScaledSize(full.scaled(QSize(2 * Frost::kWorkWidth, 2 * Frost::kWorkWidth), Qt::KeepAspectRatioByExpanding)
                                 .boundedTo(full));
    const QImage result = Frost::finished(Frost::blurred(reader.read(), out), out);
    if (size)
        *size = result.size();
    return result;
}
