// SPDX-License-Identifier: MIT
#pragma once

#include <QColor>
#include <QImage>
#include <QQuickImageProvider>
#include <QSize>
#include <QString>

// Serves the app's SVG icons as images in any color and size.
//
// QML asks for "image://icon/<name>/<hex color>", e.g. image://icon/wifi/9cc3ff.
// The SVG files draw with stroke="currentColor"; we substitute the requested
// color and rasterize at exactly the requested size, so icons stay sharp.
// Qt caches every result, so each (name, color, size) is drawn only once and
// is then an ordinary texture for the GPU.
class IconProvider : public QQuickImageProvider
{
public:
    IconProvider();

    QImage requestImage(const QString &id, QSize *size, const QSize &requestedSize) override;

    // Pure helper, unit tested. Unknown names give a transparent image.
    static QImage render(const QString &name, const QColor &color, const QSize &size);
};
