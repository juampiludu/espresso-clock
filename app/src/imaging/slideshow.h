// SPDX-License-Identifier: MIT
#pragma once

#include <QDateTime>
#include <QString>
#include <QStringList>

// Which photo the clock shows, and which one comes next. Kept in
// <library>/show.json: the photo service writes it, the clock only reads it.
//
// The order is the library's, or random but in rounds, like a shuffled deck: no
// photo comes back until every other one had its turn.
struct Slideshow {
    QString current;
    QDateTime since;    // when `current` came up
    int every = 30;     // minutes; 0: stay on `current`
    bool shuffle = true;
    QStringList off;    // photos out of the rotation
    QStringList round;  // photos already shown in this round

    static bool isInterval(int minutes); // one of the choices of the design

    static Slideshow load(const QString &library);
    bool save(const QString &library) const;

    // Shows this photo now; it stays for a whole interval.
    void show(const QString &id, const QDateTime &now);
    // Moves on to another photo of the rotation. False when there is no other.
    bool advance(const QStringList &library, const QDateTime &now);
    // Drops photos that are gone, and replaces `current` if it is one of them.
    void reconcile(const QStringList &library, const QDateTime &now);

    // Milliseconds until the next photo: 0 = now, -1 = never.
    qint64 remaining(const QDateTime &now) const;
    // When the next photo comes; invalid when `current` just stays.
    QDateTime next(const QStringList &library) const;
};
