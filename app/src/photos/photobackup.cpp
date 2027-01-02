// SPDX-License-Identifier: MIT
#include "photobackup.h"

#include "agendaevent.h"

#include <QDir>
#include <QFile>
#include <QFileInfo>
#include <QSaveFile>
#include <QStorageInfo>

#include <algorithm>

namespace {
const QString kShow = QStringLiteral("show.json");
const QString kMeta = QStringLiteral("meta.json");

QString asDirectory(const QString &path)
{
    return path.isEmpty() ? path : QDir(path).absolutePath() + QLatin1Char('/');
}

QFileInfoList filesIn(const QString &dir)
{
    return QDir(dir).entryInfoList(QDir::Files | QDir::NoSymLinks, QDir::Name);
}

QByteArray contents(const QString &path)
{
    QFile file(path);
    return file.open(QIODevice::ReadOnly) ? file.readAll() : QByteArray();
}

// QSaveFile and not QFile::copy(): it waits until the data is on the disk, so
// the rename that comes after never names a file that is still empty.
bool copyFile(const QString &from, const QString &to)
{
    QFile source(from);
    if (!source.open(QIODevice::ReadOnly))
        return false;
    const QByteArray data = source.readAll();
    QSaveFile file(to);
    return source.error() == QFile::NoError && file.open(QIODevice::WriteOnly)
           && file.write(data) == data.size() && file.commit();
}

// Same settings and revision (meta.json), and the same files.
bool isSame(const QString &a, const QString &b)
{
    const QFileInfoList left = filesIn(a);
    const QFileInfoList right = filesIn(b);
    return std::equal(left.begin(), left.end(), right.begin(), right.end(),
                      [](const QFileInfo &x, const QFileInfo &y) {
                          return x.fileName() == y.fileName() && x.size() == y.size();
                      })
           && contents(a + kMeta) == contents(b + kMeta);
}

// Copies the photo's directory under a hidden name, and then renames it: it is
// there whole or not at all, also if the power goes or the card is pulled out.
bool copyPhoto(const QString &from, const QString &to, const QString &id)
{
    const QString temporary = to + QStringLiteral(".new-") + id;
    QDir(temporary).removeRecursively();
    bool done = QDir().mkpath(temporary);
    for (const QFileInfo &file : filesIn(from + id))
        done = done && copyFile(file.filePath(), temporary + QLatin1Char('/') + file.fileName());
    done = done && (!QFileInfo::exists(to + id) || QDir(to + id).removeRecursively())
           && QDir().rename(temporary, to + id);
    if (!done)
        QDir(temporary).removeRecursively();
    return done;
}

// A photo that can be shown: its meta.json is good and no picture is missing.
bool isWhole(const PhotoStore &store, const QString &id)
{
    const auto photo = store.photo(id);
    if (!photo)
        return false;
    for (auto file : {PhotoStore::Source, PhotoStore::Screen, PhotoStore::Thumb, PhotoStore::Frost})
        if (QFileInfo(store.path(*photo, file)).size() == 0)
            return false;
    return true;
}
} // namespace

PhotoBackup::PhotoBackup(const QString &library, const QString &card)
    : m_library(asDirectory(library)), m_card(asDirectory(card))
{
}

bool PhotoBackup::present() const
{
    return !m_card.isEmpty() && QFileInfo(m_card).isDir();
}

qint64 PhotoBackup::bytesFree() const
{
    return present() ? std::max<qint64>(0, QStorageInfo(m_card).bytesAvailable()) : 0;
}

QStringList PhotoBackup::restorable() const
{
    QStringList ids;
    if (!present())
        return ids;
    const PhotoStore library(m_library);
    const PhotoStore card(m_card);
    for (const PhotoStore::Photo &photo : card.photos())
        if (!library.photo(photo.id) && isWhole(card, photo.id))
            ids.append(photo.id);
    return ids;
}

bool PhotoBackup::update(const QString &id) const
{
    if (!PhotoStore(m_library).photo(id))
        return true;
    return present() && (isSame(m_library + id, m_card + id) || copyPhoto(m_library, m_card, id));
}

bool PhotoBackup::updateShow() const
{
    return present() && Slideshow::load(m_library).save(m_card);
}

bool PhotoBackup::updateEvents() const
{
    // Without the file there is nothing to copy, and what the card has stays.
    const QString from = AgendaFile::path(m_library);
    return present() && (!QFile::exists(from) || copyFile(from, AgendaFile::path(m_card)));
}

bool PhotoBackup::restoreEvents() const
{
    const QString to = AgendaFile::path(m_library);
    return present() && !QFile::exists(to) && copyFile(AgendaFile::path(m_card), to);
}

bool PhotoBackup::remove(const QStringList &ids) const
{
    if (!present())
        return false;
    const PhotoStore library(m_library);
    bool done = true;
    for (const QString &id : ids)
        if (PhotoStore::isId(id) && !library.photo(id) && QFileInfo::exists(m_card + id))
            done = QDir(m_card + id).removeRecursively() && done;
    return done;
}

bool PhotoBackup::restore(const QString &id) const
{
    if (PhotoStore(m_library).photo(id))
        return true;
    return present() && isWhole(PhotoStore(m_card), id) && copyPhoto(m_card, m_library, id);
}

bool PhotoBackup::setAside(const QStringList &ids, const QDateTime &now) const
{
    const QString old = m_card + QStringLiteral("old-") + now.toString(QStringLiteral("yyyyMMdd-HHmmss"));
    if (!present() || !QDir().mkpath(old))
        return false;
    copyFile(m_card + kShow, old + QLatin1Char('/') + kShow); // it may not be there
    bool done = true;
    for (const QString &id : ids)
        if (PhotoStore::isId(id))
            done = QDir().rename(m_card + id, old + QLatin1Char('/') + id) && done;
    return done;
}
