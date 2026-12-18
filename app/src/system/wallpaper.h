// SPDX-License-Identifier: MIT
#pragma once

#include <QObject>
#include <QUrl>
#include <QtQml/qqmlregistration.h>

// The photo behind the clock page.
//
// Stage 4.3: a single file, ESPRESSO_WALLPAPER or
// /var/lib/espresso-clock/wallpaper.jpg. Stage 4.6 turns this into the photo
// pipeline: a rotation of imported, pre-scaled photos, each with its accent
// color and scrim.
class Wallpaper : public QObject
{
    Q_OBJECT
    QML_ELEMENT
    QML_SINGLETON
    Q_PROPERTY(bool available READ available CONSTANT)
    Q_PROPERTY(QUrl source READ source CONSTANT)

public:
    explicit Wallpaper(QObject *parent = nullptr);

    bool available() const { return !m_source.isEmpty(); }
    QUrl source() const { return m_source; }

private:
    QUrl m_source;
};
