// SPDX-License-Identifier: MIT
#pragma once

#include <QColor>
#include <QObject>
#include <QUrl>
#include <QtQml/qqmlregistration.h>

// The photo behind the app, and the color it suggests.
//
// Stage 4.3: a single file, ESPRESSO_WALLPAPER or
// /var/lib/espresso-clock/wallpaper.jpg. Stage 4.6 turns this into the photo
// pipeline: a rotation of imported, pre-scaled photos, each with its palette,
// blurred copy and scrim stored next to it.
//
// `dominant` is the photo's main color by hue (see ColorScience). The design
// system snaps it to a palette; it is never shown as is. It is computed at
// startup, before the first frame, so the UI never flashes another palette:
// JPEG decodes straight to 1/8 of its size, so this takes a few ms.
// ESPRESSO_SEED=#rrggbb overrides it (development).
class Wallpaper : public QObject
{
    Q_OBJECT
    QML_ELEMENT
    QML_SINGLETON
    Q_PROPERTY(bool available READ available CONSTANT)
    Q_PROPERTY(QUrl source READ source CONSTANT)
    // The same file as a local path (for image providers).
    Q_PROPERTY(QString path READ path CONSTANT)
    Q_PROPERTY(QColor dominant READ dominant NOTIFY dominantChanged)
    Q_PROPERTY(bool hasDominant READ hasDominant NOTIFY dominantChanged)

public:
    explicit Wallpaper(QObject *parent = nullptr);

    bool available() const { return !m_source.isEmpty(); }
    QUrl source() const { return m_source; }
    QString path() const { return m_source.toLocalFile(); }
    QColor dominant() const { return m_dominant; }
    bool hasDominant() const { return m_dominant.isValid(); }

    // Decodes a small copy of the file and finds its color.
    static QColor dominantOfFile(const QString &path);

signals:
    void dominantChanged();

private:
    QUrl m_source;
    QColor m_dominant;
};
