// SPDX-License-Identifier: MIT
#pragma once

#include <QColor>
#include <QFileSystemWatcher>
#include <QObject>
#include <QTimer>
#include <QUrl>
#include <QtQml/qqmlregistration.h>

// The photo behind the app, and what the UI needs to know about it.
//
// It follows the photo library (PhotoStore) of espresso-photos, which decides
// what to show and writes it in show.json. This side only reads. The kernel
// tells when the directory changes (inotify), so waiting costs nothing.
//   ESPRESSO_PHOTOS     the library (default: /var/lib/espresso-photos)
//   ESPRESSO_WALLPAPER  a single file, shown while the library is empty
//                       (default: /var/lib/espresso-clock/wallpaper.jpg)
//   ESPRESSO_SEED       #rrggbb, instead of the photo's color (development)
//
// `dominant` is the photo's main color by hue (see ColorScience). The design
// system snaps it to a palette; it is never shown as is. The first photo is
// known before the first frame, so the UI never flashes another palette.
class Wallpaper : public QObject
{
    Q_OBJECT
    QML_ELEMENT
    QML_SINGLETON
    Q_PROPERTY(bool available READ available NOTIFY changed)
    Q_PROPERTY(QUrl source READ source NOTIFY changed)
    // For the frost image provider, local paths: the photo, and its small
    // blurred copy when the library has one (else empty).
    Q_PROPERTY(QString path READ path NOTIFY changed)
    Q_PROPERTY(QString blurredPath READ blurredPath NOTIFY changed)
    Q_PROPERTY(QColor dominant READ dominant NOTIFY changed)
    Q_PROPERTY(bool hasDominant READ hasDominant NOTIFY changed)
    // Extra darkening this photo needs behind the clock (PhotoRender::scrimFor).
    Q_PROPERTY(double scrim READ scrim NOTIFY changed)

public:
    explicit Wallpaper(QObject *parent = nullptr);

    bool available() const { return !m_photo.path.isEmpty(); }
    QUrl source() const { return available() ? QUrl::fromLocalFile(m_photo.path) : QUrl(); }
    QString path() const { return m_photo.path; }
    QString blurredPath() const { return m_photo.blurredPath; }
    QColor dominant() const { return m_photo.dominant; }
    bool hasDominant() const { return m_photo.dominant.isValid(); }
    double scrim() const { return m_photo.scrim; }

    // Decodes a small copy of the file and finds its color.
    static QColor dominantOfFile(const QString &path);

signals:
    void changed();

private:
    struct Photo {
        QString path;
        QString blurredPath;
        QColor dominant;
        double scrim = 0;
    };

    Photo find() const;
    void watch();
    void reload();

    const QString m_library;
    Photo m_photo;
    QFileSystemWatcher m_watcher;
    QTimer m_settle;
};
