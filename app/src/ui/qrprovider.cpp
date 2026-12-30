// SPDX-License-Identifier: MIT
#include "qrprovider.h"

#include "qrcode.h"

#include <QPainter>
#include <QUrl>

QrProvider::QrProvider() : QQuickImageProvider(QQuickImageProvider::Image) {}

QImage QrProvider::requestImage(const QString &id, QSize *size, const QSize &requestedSize)
{
    const QImage code = QrCode::encode(QUrl::fromPercentEncoding(id.toUtf8()).toUtf8());
    if (code.isNull())
        return {};
    const int side = requestedSize.width() > 0 ? requestedSize.width() : 292;
    const int module = qMax(1, side / code.width());
    QImage image(side, side, QImage::Format_RGB32);
    image.fill(Qt::white);
    const int length = code.width() * module, margin = (side - length) / 2;
    QPainter(&image).drawImage(QRect(margin, margin, length, length), code); // nearest pixel
    if (size)
        *size = image.size();
    return image;
}
