// SPDX-License-Identifier: MIT
#include "wallpaper.h"

#include <QFileInfo>
#include <QtGlobal>

Wallpaper::Wallpaper(QObject *parent) : QObject(parent)
{
    const QString path = qEnvironmentVariable(
        "ESPRESSO_WALLPAPER", QStringLiteral("/var/lib/espresso-clock/wallpaper.jpg"));
    if (QFileInfo(path).isReadable())
        m_source = QUrl::fromLocalFile(QFileInfo(path).absoluteFilePath());
}
