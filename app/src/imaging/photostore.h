// SPDX-License-Identifier: MIT
#pragma once

#include "photorender.h"

#include <QDateTime>
#include <QList>
#include <QString>
#include <optional>

// The photo library on disk. One directory per photo:
//
//   <root>/<id>/source.jpg        up to 2048 px, to crop it again
//               screen.<rev>.jpg  1024x600, ready to show
//               thumb.<rev>.jpg   for grids
//               frost.<rev>.png   small blurred copy (lossless: it is scaled up)
//               meta.json         name, date, crop, color, scrim and <rev>
//
// Two processes read it (the service and the clock) and power can go at any
// moment, so a photo is always seen whole:
//   - a new one is written under a hidden name and then renamed, which the
//     file system does in one step;
//   - a new crop writes files with the next <rev>, and only then replaces
//     meta.json, which says which <rev> is good. The new names also keep
//     caches (QML, browsers) from showing the old picture.
//
// The id is the start of the SHA-256 of the uploaded file: the same photo sent
// twice is stored once.
class PhotoStore
{
public:
    struct Photo {
        QString id;
        QString name; // file name on the phone
        QDateTime added;
        PhotoRender::Crop crop;
        QColor dominant; // invalid: a grey photo
        double scrim = 0;
        int rev = 1;
    };
    enum File { Source, Screen, Thumb, Frost };

    // Enough for months of rotation; past it a grid is no longer usable.
    static constexpr int kMaxPhotos = 500;

    explicit PhotoStore(const QString &root);

    // Oldest first. Directories without a readable meta.json are skipped.
    QList<Photo> photos() const;
    std::optional<Photo> photo(const QString &id) const;
    // Empty when the id is not a valid one (it may come from the network).
    QString path(const Photo &photo, File file) const;

    // Imports an uploaded file. A photo that is already there is returned as it is.
    std::optional<Photo> add(const QByteArray &file, const QString &name,
                             const PhotoRender::Crop &crop = {}, QString *error = nullptr);
    bool setCrop(const QString &id, const PhotoRender::Crop &crop, QString *error = nullptr);
    bool remove(const QString &id);

    // 16 hex digits: anything else (such as "../..") never reaches the disk.
    static bool isId(const QString &id);

private:
    QString m_root;
};
