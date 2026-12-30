// SPDX-License-Identifier: MIT
#pragma once

#include <QImage>
#include <QQuickImageProvider>

// image://rounded/<radius>/<path>, percent-encoded: a local picture that fills
// sourceSize, with its corners cut round.
//
// QML's `clip` only cuts rectangles, and masking on the GPU costs a texture or
// a shader per picture and frame. Here the corners are cut once, on Qt's image
// loading thread, and the grid scrolls plain textures.
class RoundedProvider : public QQuickImageProvider
{
public:
    RoundedProvider();
    QImage requestImage(const QString &id, QSize *size, const QSize &requestedSize) override;
};
