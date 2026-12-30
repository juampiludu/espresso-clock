// SPDX-License-Identifier: MIT
#include "slideshow.h"

#include <QFile>
#include <QJsonArray>
#include <QJsonDocument>
#include <QJsonObject>
#include <QRandomGenerator>
#include <QSaveFile>

#include <algorithm>

namespace {
QString filePath(const QString &library)
{
    return library + QStringLiteral("/show.json");
}

QStringList strings(const QJsonValue &array)
{
    QStringList list;
    for (const QJsonValue &v : array.toArray())
        list.append(v.toString());
    return list;
}
} // namespace

bool Slideshow::isInterval(int minutes)
{
    return minutes == 5 || minutes == 30 || minutes == 60 || minutes == 1440 || minutes == 0;
}

Slideshow Slideshow::load(const QString &library)
{
    Slideshow s;
    QFile file(filePath(library));
    if (!file.open(QIODevice::ReadOnly))
        return s;
    const QJsonObject json = QJsonDocument::fromJson(file.readAll()).object();
    s.current = json[QStringLiteral("current")].toString();
    s.since = QDateTime::fromString(json[QStringLiteral("since")].toString(), Qt::ISODate);
    if (const int every = json[QStringLiteral("every")].toInt(s.every); isInterval(every))
        s.every = every;
    s.shuffle = json[QStringLiteral("shuffle")].toBool(s.shuffle);
    s.off = strings(json[QStringLiteral("off")]);
    s.round = strings(json[QStringLiteral("round")]);
    return s;
}

bool Slideshow::save(const QString &library) const
{
    const QJsonObject json{
        {QStringLiteral("version"), 1},
        {QStringLiteral("current"), current},
        {QStringLiteral("since"), since.toString(Qt::ISODate)},
        {QStringLiteral("every"), every},
        {QStringLiteral("shuffle"), shuffle},
        {QStringLiteral("off"), QJsonArray::fromStringList(off)},
        {QStringLiteral("round"), QJsonArray::fromStringList(round)},
    };
    QSaveFile file(filePath(library));
    return file.open(QIODevice::WriteOnly) && file.write(QJsonDocument(json).toJson()) > 0 && file.commit();
}

void Slideshow::show(const QString &id, const QDateTime &now)
{
    current = id;
    since = now;
    if (!round.contains(id))
        round.append(id);
}

bool Slideshow::advance(const QStringList &library, const QDateTime &now)
{
    if (!shuffle) {
        // The one after `current`, going around. When `current` was deleted
        // indexOf() is -1, so this starts from the first.
        const qsizetype from = library.indexOf(current);
        for (qsizetype i = 1; i <= library.size(); ++i) {
            const QString &id = library.at((from + i) % library.size());
            if (id != current && !off.contains(id)) {
                show(id, now);
                return true;
            }
        }
        since = now;
        return false;
    }

    QStringList next;
    const auto collect = [&] {
        for (const QString &id : library)
            if (id != current && !off.contains(id) && !round.contains(id))
                next.append(id);
    };
    collect();
    if (next.isEmpty()) { // everyone had a turn: a new round
        round.clear();
        collect();
    }
    if (next.isEmpty()) {
        since = now;
        return false;
    }
    show(next.at(QRandomGenerator::global()->bounded(next.size())), now);
    return true;
}

void Slideshow::reconcile(const QStringList &library, const QDateTime &now)
{
    const auto gone = [&](const QString &id) { return !library.contains(id); };
    off.removeIf(gone);
    round.removeIf(gone);
    if (!current.isEmpty() && library.contains(current))
        return;
    current.clear();
    // Every photo may be out of the rotation: still show one of them.
    if (!advance(library, now) && !library.isEmpty())
        show(library.constFirst(), now);
}

qint64 Slideshow::remaining(const QDateTime &now) const
{
    if (every == 0 || current.isEmpty())
        return -1;
    const qint64 whole = qint64(every) * 60'000;
    // A start in the future: the system clock was set back. Count from now.
    if (!since.isValid() || since > now)
        return since.isValid() ? whole : 0;
    return qMax<qint64>(0, whole - since.msecsTo(now));
}

QDateTime Slideshow::next(const QStringList &library) const
{
    const bool others = std::any_of(library.begin(), library.end(),
                                    [&](const QString &id) { return id != current && !off.contains(id); });
    return every > 0 && others ? since.addSecs(qint64(every) * 60) : QDateTime();
}
