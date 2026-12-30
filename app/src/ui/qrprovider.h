// SPDX-License-Identifier: MIT
#pragma once

#include <QImage>
#include <QQuickImageProvider>

// image://qr/<text>, percent-encoded: a QR code (QrCode) on white, as large as
// whole pixels per module allow inside sourceSize, so every module is the same
// size. Readers need a white margin of four modules around it: leave it there.
class QrProvider : public QQuickImageProvider
{
public:
    QrProvider();
    QImage requestImage(const QString &id, QSize *size, const QSize &requestedSize) override;
};
