// SPDX-License-Identifier: MIT
#include "wallpaper.h"

#include "colorscience.h"
#include "photostore.h"
#include "slideshow.h"

#include <QFileInfo>
#include <QImageReader>
#include <QtGlobal>

Wallpaper::Wallpaper(QObject *parent)
    : QObject(parent),
      m_library(qEnvironmentVariable("ESPRESSO_PHOTOS", QStringLiteral("/var/lib/espresso-photos")))
{
    // One upload touches the directory several times: look once, at the end.
    m_settle.setSingleShot(true);
    m_settle.setInterval(200);
    connect(&m_settle, &QTimer::timeout, this, &Wallpaper::reload);
    connect(&m_watcher, &QFileSystemWatcher::directoryChanged, &m_settle, qOverload<>(&QTimer::start));
    watch();
    m_photo = find();
}

// Watches the library, or while it does not exist, the directory that will
// hold it. Files in it are replaced with a rename, which counts as a change
// of the directory.
void Wallpaper::watch()
{
    const QString target = QFileInfo(m_library).isDir() ? m_library : QFileInfo(m_library).absolutePath();
    if (m_watcher.directories() == QStringList{target})
        return;
    if (!m_watcher.directories().isEmpty())
        m_watcher.removePaths(m_watcher.directories());
    if (QFileInfo(target).isDir())
        m_watcher.addPath(target);
}

void Wallpaper::reload()
{
    watch();
    const Photo photo = find();
    // The path has the photo's id and revision in it: same path, same photo.
    if (photo.path == m_photo.path)
        return;
    m_photo = photo;
    emit changed();
}

Wallpaper::Photo Wallpaper::find() const
{
    Photo result;
    const PhotoStore store(m_library);
    if (const auto photo = store.photo(Slideshow::load(m_library).current)) {
        result = {store.path(*photo, PhotoStore::Screen), store.path(*photo, PhotoStore::Frost),
                  photo->dominant, photo->scrim};
    } else {
        const QFileInfo file(qEnvironmentVariable("ESPRESSO_WALLPAPER",
                                                  QStringLiteral("/var/lib/espresso-clock/wallpaper.jpg")));
        if (file.isReadable()) {
            result.path = file.absoluteFilePath();
            // JPEG decodes straight to 1/8 of its size: a few ms.
            result.dominant = dominantOfFile(result.path);
        }
    }
    if (const QColor seed(qEnvironmentVariable("ESPRESSO_SEED")); seed.isValid())
        result.dominant = seed;
    return result;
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
