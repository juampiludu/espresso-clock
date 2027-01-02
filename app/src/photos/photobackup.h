// SPDX-License-Identifier: MIT
#pragma once

#include "photostore.h"
#include "slideshow.h"

#include <QString>
#include <QStringList>

// The copy of the library on the microSD: the same directories, so bringing a
// photo back is only copying it.
//
//   <card>/<id>/          as in PhotoStore
//          show.json      the slideshow's settings
//          events.json    the calendar's events
//          old-<date>/    copies that were set aside, see setAside()
//
// A copy must outlive the library, so nothing here deletes a photo because the
// library does not have it: after a new installation the library is empty, and
// that must not empty the card too. Only remove() deletes, when someone
// deleted the photo.
//
// <card> is a directory that only exists on the card. Without it there is no
// card, and nothing is ever written to the empty mount point.
//
// Everything reads or writes files: for the service's worker thread.
class PhotoBackup
{
public:
    PhotoBackup(const QString &library, const QString &card);

    bool present() const;
    qint64 bytesFree() const;
    // Photos that are whole on the card and not in the library, oldest first.
    QStringList restorable() const;
    Slideshow show() const { return Slideshow::load(m_card); }

    // False: it could not be written. A photo that is already the same, or
    // that is not in the library any more, is fine as it is.
    bool update(const QString &id) const;
    bool updateShow() const;
    bool updateEvents() const;
    // For a new installation: only if the library has no events.json.
    bool restoreEvents() const;
    bool remove(const QStringList &ids) const;
    bool restore(const QString &id) const;
    // Moves these photos out of the way, without deleting them.
    bool setAside(const QStringList &ids, const QDateTime &now) const;

private:
    QString m_library; // both with a / at the end
    QString m_card;
};
