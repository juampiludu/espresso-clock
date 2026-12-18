// SPDX-License-Identifier: MIT
#include "iconprovider.h"

#include <QFile>
#include <QPainter>
#include <QSvgRenderer>

namespace {
constexpr int kDefaultSize = 24;
const QString kIconDir = QStringLiteral(":/qt/qml/EspressoClock/Ui/icons/");
} // namespace

IconProvider::IconProvider() : QQuickImageProvider(QQuickImageProvider::Image) {}

QImage IconProvider::requestImage(const QString &id, QSize *size, const QSize &requestedSize)
{
    // id = "<name>/<hex color>"
    const int slash = id.lastIndexOf(QLatin1Char('/'));
    const QString name = slash < 0 ? id : id.left(slash);
    const QColor color = slash < 0 ? QColor(Qt::white) : QColor(QLatin1Char('#') + id.mid(slash + 1));

    const QSize target(requestedSize.width() > 0 ? requestedSize.width() : kDefaultSize,
                       requestedSize.height() > 0 ? requestedSize.height() : kDefaultSize);
    if (size)
        *size = target;
    return render(name, color.isValid() ? color : QColor(Qt::white), target);
}

QImage IconProvider::render(const QString &name, const QColor &color, const QSize &size)
{
    QImage image(size, QImage::Format_ARGB32_Premultiplied);
    image.fill(Qt::transparent);

    QFile file(kIconDir + name + QStringLiteral(".svg"));
    if (!file.open(QIODevice::ReadOnly)) {
        qWarning("IconProvider: unknown icon \"%s\"", qPrintable(name));
        return image;
    }
    QByteArray svg = file.readAll();
    svg.replace("currentColor", color.name(QColor::HexRgb).toLatin1());

    QSvgRenderer renderer(svg);
    QPainter painter(&image);
    painter.setRenderHint(QPainter::Antialiasing);
    renderer.render(&painter);
    painter.end();

    // Alpha is applied as a whole, so a translucent color fades the icon.
    if (color.alpha() < 255) {
        QImage faded(size, QImage::Format_ARGB32_Premultiplied);
        faded.fill(Qt::transparent);
        QPainter p(&faded);
        p.setOpacity(color.alphaF());
        p.drawImage(0, 0, image);
        return faded;
    }
    return image;
}
