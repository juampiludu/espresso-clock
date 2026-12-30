// SPDX-License-Identifier: MIT
#include "roundedprovider.h"

#include <QImageReader>
#include <QPainter>
#include <QUrl>

RoundedProvider::RoundedProvider() : QQuickImageProvider(QQuickImageProvider::Image) {}

QImage RoundedProvider::requestImage(const QString &id, QSize *size, const QSize &requestedSize)
{
    const int radius = id.section(QLatin1Char('/'), 0, 0).toInt();
    const QImage photo = QImageReader(QUrl::fromPercentEncoding(id.section(QLatin1Char('/'), 1).toUtf8())).read();
    if (photo.isNull())
        return {};
    const QSize out = requestedSize.isEmpty() ? photo.size() : requestedSize;
    const QImage scaled = photo.scaled(out, Qt::KeepAspectRatioByExpanding, Qt::SmoothTransformation);

    QImage image(out, QImage::Format_ARGB32_Premultiplied);
    image.fill(Qt::transparent);
    QPainter painter(&image);
    painter.setRenderHint(QPainter::Antialiasing);
    painter.setPen(Qt::NoPen);
    QBrush brush(scaled);
    brush.setTransform(QTransform::fromTranslate((out.width() - scaled.width()) / 2, (out.height() - scaled.height()) / 2));
    painter.setBrush(brush);
    painter.drawRoundedRect(image.rect(), radius, radius);
    painter.end();
    if (size)
        *size = image.size();
    return image;
}
