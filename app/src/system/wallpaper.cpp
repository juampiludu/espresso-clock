// SPDX-License-Identifier: MIT
#include "wallpaper.h"

#include "colorscience.h"

#include <QFileInfo>
#include <QImageReader>
#include <QtGlobal>

Wallpaper::Wallpaper(QObject *parent) : QObject(parent)
{
    const QString path = qEnvironmentVariable(
        "ESPRESSO_WALLPAPER", QStringLiteral("/var/lib/espresso-clock/wallpaper.jpg"));
    if (QFileInfo(path).isReadable())
        m_source = QUrl::fromLocalFile(QFileInfo(path).absoluteFilePath());

    const QColor seed(qEnvironmentVariable("ESPRESSO_SEED"));
    if (seed.isValid())
        m_dominant = seed;
    else if (available())
        m_dominant = dominantOfFile(m_source.toLocalFile());
}

QColor Wallpaper::dominantOfFile(const QString &path)
{
    QImageReader reader(path);
    reader.setAutoTransform(true);
    // JPEG can decode straight to a fraction of its size, so this is cheap.
    const QSize size = reader.size();
    if (size.isValid())
        reader.setScaledSize(size.scaled(192, 192, Qt::KeepAspectRatio));
    return ColorScience::dominantColor(reader.read());
}
