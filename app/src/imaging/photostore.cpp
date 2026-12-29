// SPDX-License-Identifier: MIT
#include "photostore.h"

#include <QCryptographicHash>
#include <QDir>
#include <QFile>
#include <QImageWriter>
#include <QJsonDocument>
#include <QJsonObject>
#include <QSaveFile>

#include <algorithm>

using namespace PhotoRender;

namespace {
constexpr int kIdLength = 16;
const QString kNewPrefix = QStringLiteral(".new-");

QString fileName(PhotoStore::File file, int rev)
{
    switch (file) {
    case PhotoStore::Source: return QStringLiteral("source.jpg");
    case PhotoStore::Screen: return QStringLiteral("screen.%1.jpg").arg(rev);
    case PhotoStore::Thumb: return QStringLiteral("thumb.%1.jpg").arg(rev);
    case PhotoStore::Frost: return QStringLiteral("frost.%1.png").arg(rev);
    }
    return {};
}

bool saveImage(const QImage &image, const QString &path, const char *format, int quality)
{
    QSaveFile file(path);
    if (!file.open(QIODevice::WriteOnly))
        return false;
    QImageWriter writer(&file, format);
    writer.setQuality(quality);
    return writer.write(image) && file.commit();
}

bool saveRendered(const Rendered &r, const QString &dir, int rev)
{
    return saveImage(r.screen, dir + fileName(PhotoStore::Screen, rev), "jpeg", 92)
           && saveImage(r.thumb, dir + fileName(PhotoStore::Thumb, rev), "jpeg", 85)
           && saveImage(r.frost, dir + fileName(PhotoStore::Frost, rev), "png", -1);
}

bool saveMeta(const PhotoStore::Photo &p, const QString &dir)
{
    const QJsonObject json{
        {QStringLiteral("version"), 1},
        {QStringLiteral("name"), p.name},
        {QStringLiteral("added"), p.added.toString(Qt::ISODateWithMs)},
        {QStringLiteral("crop"), QJsonObject{{QStringLiteral("x"), p.crop.x},
                                             {QStringLiteral("y"), p.crop.y},
                                             {QStringLiteral("zoom"), p.crop.zoom}}},
        {QStringLiteral("dominant"), p.dominant.isValid() ? QJsonValue(p.dominant.name()) : QJsonValue()},
        {QStringLiteral("scrim"), p.scrim},
        {QStringLiteral("rev"), p.rev},
    };
    QSaveFile file(dir + QStringLiteral("meta.json"));
    return file.open(QIODevice::WriteOnly) && file.write(QJsonDocument(json).toJson()) > 0 && file.commit();
}

bool fail(QString *error, const QString &why)
{
    if (error)
        *error = why;
    return false;
}
} // namespace

PhotoStore::PhotoStore(const QString &root) : m_root(QDir(root).absolutePath() + QLatin1Char('/'))
{
}

bool PhotoStore::isId(const QString &id)
{
    return id.size() == kIdLength && std::all_of(id.begin(), id.end(), [](QChar c) {
               return (c >= QLatin1Char('0') && c <= QLatin1Char('9')) || (c >= QLatin1Char('a') && c <= QLatin1Char('f'));
           });
}

QString PhotoStore::path(const Photo &photo, File file) const
{
    return isId(photo.id) ? m_root + photo.id + QLatin1Char('/') + fileName(file, photo.rev) : QString();
}

std::optional<PhotoStore::Photo> PhotoStore::photo(const QString &id) const
{
    if (!isId(id))
        return {};
    QFile file(m_root + id + QStringLiteral("/meta.json"));
    if (!file.open(QIODevice::ReadOnly))
        return {};
    const QJsonObject json = QJsonDocument::fromJson(file.readAll()).object();
    Photo p;
    p.id = id;
    p.rev = json[QStringLiteral("rev")].toInt();
    p.added = QDateTime::fromString(json[QStringLiteral("added")].toString(), Qt::ISODateWithMs);
    if (p.rev < 1 || !p.added.isValid())
        return {};
    p.name = json[QStringLiteral("name")].toString();
    const QJsonObject crop = json[QStringLiteral("crop")].toObject();
    p.crop = Crop{crop[QStringLiteral("x")].toDouble(0.5), crop[QStringLiteral("y")].toDouble(0.5),
                  crop[QStringLiteral("zoom")].toDouble(1)}.sane();
    p.dominant = QColor(json[QStringLiteral("dominant")].toString());
    p.scrim = std::clamp(json[QStringLiteral("scrim")].toDouble(), 0.0, kMaxScrim);
    return p;
}

QList<PhotoStore::Photo> PhotoStore::photos() const
{
    QList<Photo> list;
    const QStringList names = QDir(m_root).entryList(QDir::Dirs | QDir::NoDotAndDotDot);
    for (const QString &name : names)
        if (const auto p = photo(name))
            list.append(*p);
    std::sort(list.begin(), list.end(), [](const Photo &a, const Photo &b) {
        return a.added != b.added ? a.added < b.added : a.id < b.id;
    });
    return list;
}

std::optional<PhotoStore::Photo> PhotoStore::add(const QByteArray &file, const QString &name,
                                                 const Crop &crop, QString *error)
{
    const QString id = QString::fromLatin1(
        QCryptographicHash::hash(file, QCryptographicHash::Sha256).toHex().left(kIdLength));
    if (const auto known = photo(id))
        return known;
    if (photos().size() >= kMaxPhotos) {
        fail(error, QStringLiteral("the library is full"));
        return {};
    }
    const QImage source = decode(file, error);
    if (source.isNull())
        return {};

    Photo p;
    p.id = id;
    p.name = name;
    p.added = QDateTime::currentDateTimeUtc();
    p.crop = crop.sane();
    const Rendered r = render(source, p.crop);
    p.dominant = r.dominant;
    p.scrim = r.scrim;

    // Leftovers of an import that was cut short, and a directory whose
    // meta.json is unreadable, would block the rename.
    const QString temporary = m_root + kNewPrefix + id;
    QDir(temporary).removeRecursively();
    QDir(m_root + id).removeRecursively();
    const QString dir = temporary + QLatin1Char('/');
    // Always encoded again, even when it was small enough: the original may
    // carry the place where it was taken (EXIF).
    if (!QDir().mkpath(temporary) || !saveImage(source, dir + fileName(Source, 1), "jpeg", 90)
        || !saveRendered(r, dir, p.rev) || !saveMeta(p, dir) || !QDir().rename(temporary, m_root + id)) {
        QDir(temporary).removeRecursively();
        fail(error, QStringLiteral("could not write the photo"));
        return {};
    }
    return p;
}

bool PhotoStore::setCrop(const QString &id, const Crop &crop, QString *error)
{
    auto p = photo(id);
    if (!p)
        return fail(error, QStringLiteral("no such photo"));
    if (p->crop == crop.sane())
        return true;
    QImage source(path(*p, Source));
    if (source.isNull())
        return fail(error, QStringLiteral("could not read the photo"));

    const Photo old = *p;
    p->crop = crop.sane();
    p->rev = old.rev + 1;
    const Rendered r = render(source, p->crop);
    p->dominant = r.dominant;
    p->scrim = r.scrim;
    const QString dir = m_root + id + QLatin1Char('/');
    const bool saved = saveRendered(r, dir, p->rev) && saveMeta(*p, dir);
    // Whichever revision meta.json does not name is garbage now.
    for (File file : {Screen, Thumb, Frost})
        QFile::remove(path(saved ? old : *p, file));
    return saved || fail(error, QStringLiteral("could not write the photo"));
}

bool PhotoStore::remove(const QString &id)
{
    if (!photo(id))
        return false;
    // Without meta.json the photo is gone for every reader, at once.
    return QFile::remove(m_root + id + QStringLiteral("/meta.json"))
           && QDir(m_root + id).removeRecursively();
}
