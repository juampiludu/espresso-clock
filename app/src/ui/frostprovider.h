// SPDX-License-Identifier: MIT
#pragma once

#include <QImage>
#include <QQuickImageProvider>
#include <QSize>
#include <QString>

// Serves the "frosted glass" copy of a photo (Frost), for the backdrop of every
// page but the clock.
//
// QML asks for one of these, with a sourceSize (the screen):
//   image://frost/ready/<path>  a small blurred copy, stored by the importer:
//                               it only has to be enlarged;
//   image://frost/photo/<path>  any photo: it is blurred first.
// Paths are local and percent-encoded. The work runs on Qt's image loading
// thread when the Image is asynchronous. The result is a normal texture:
// drawing it costs the GPU the same as drawing the sharp photo.
class FrostProvider : public QQuickImageProvider
{
public:
    FrostProvider();

    QImage requestImage(const QString &id, QSize *size, const QSize &requestedSize) override;
};
