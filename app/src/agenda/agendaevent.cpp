// SPDX-License-Identifier: MIT
#include "agendaevent.h"

#include <QJsonArray>
#include <QJsonDocument>

#include <algorithm>
#include <array>

namespace {
// In the order of the enums.
constexpr std::array kKinds{"event", "reminder", "birthday"};
constexpr std::array kRepeats{"never", "daily", "weekly", "monthly", "yearly"};
constexpr std::array kNotices{AgendaEvent::kNoNotice, 0, 10, 60, 1440};

template<typename Names>
int indexIn(const Names &names, const QJsonValue &value)
{
    const auto it = std::find_if(names.begin(), names.end(),
                                 [text = value.toString()](const char *name) { return text == QLatin1String(name); });
    return it == names.end() ? -1 : int(it - names.begin());
}

// That day of the month, or its last one.
QDate inMonth(int year, int month, int day)
{
    return {year, month, std::min(day, QDate(year, month, 1).daysInMonth())};
}

// On one line, without anything invisible.
QString cleanTitle(QString text)
{
    text = text.simplified();
    text.removeIf([](QChar c) { return !c.isPrint() && !c.isSurrogate() && c != QChar(0x200D); }); // the joiner of emojis
    return text;
}
} // namespace

QDate AgendaEvent::next(const QDate &from) const
{
    if (from <= date)
        return date;
    switch (repeat) {
    case Never:
        return {};
    case Daily:
        return from;
    case Weekly:
        return from.addDays((7 - date.daysTo(from) % 7) % 7);
    case Monthly: {
        const QDate day = inMonth(from.year(), from.month(), date.day());
        const QDate after = QDate(from.year(), from.month(), 1).addMonths(1);
        return day >= from ? day : inMonth(after.year(), after.month(), date.day());
    }
    case Yearly: {
        const QDate day = inMonth(from.year(), date.month(), date.day());
        return day >= from ? day : inMonth(from.year() + 1, date.month(), date.day());
    }
    }
    return {};
}

QDateTime AgendaEvent::noticeTime(const QDate &day) const
{
    if (notify == kNoNotice)
        return {};
    return QDateTime(day, isAllDay() ? QTime(kAllDayHour, 0) : time).addSecs(-60 * qint64(notify));
}

QJsonObject AgendaEvent::toJson() const
{
    QJsonObject json{{QStringLiteral("id"), id},
                     {QStringLiteral("kind"), QLatin1String(kKinds[kind])},
                     {QStringLiteral("title"), title},
                     {QStringLiteral("date"), date.toString(Qt::ISODate)},
                     {QStringLiteral("repeat"), QLatin1String(kRepeats[repeat])},
                     {QStringLiteral("notify"), notify}};
    if (!isAllDay())
        json[QStringLiteral("time")] = time.toString(QStringLiteral("HH:mm"));
    return json;
}

std::optional<AgendaEvent> AgendaEvent::fromJson(const QJsonObject &json, QString *error)
{
    const auto wrong = [error](const char *field) {
        if (error)
            *error = QLatin1String(field);
        return std::nullopt;
    };
    AgendaEvent event;
    event.id = json.value(QStringLiteral("id")).toString();

    const int kind = indexIn(kKinds, json.value(QStringLiteral("kind")));
    if (kind < 0)
        return wrong("kind");
    event.kind = Kind(kind);

    event.title = cleanTitle(json.value(QStringLiteral("title")).toString());
    if (event.title.isEmpty() || event.title.size() > kMaxTitle)
        return wrong("title");

    event.date = QDate::fromString(json.value(QStringLiteral("date")).toString(), Qt::ISODate);
    if (!event.date.isValid() || event.date.year() < 1900 || event.date.year() > 2200)
        return wrong("date");

    if (event.kind == Birthday) {
        event.repeat = Yearly; // and the whole day
    } else {
        const int repeat = indexIn(kRepeats, json.value(QStringLiteral("repeat")));
        if (repeat < 0)
            return wrong("repeat");
        event.repeat = Repeat(repeat);
        if (const QJsonValue time = json.value(QStringLiteral("time")); !time.isUndefined() && !time.isNull()) {
            event.time = QTime::fromString(time.toString(), QStringLiteral("HH:mm"));
            if (!event.time.isValid())
                return wrong("time");
        }
    }

    event.notify = json.value(QStringLiteral("notify")).toInt(kNoNotice);
    const bool known = std::find(kNotices.begin(), kNotices.end(), event.notify) != kNotices.end();
    // "10 minutes before" means nothing for a whole day.
    if (!known || (event.isAllDay() && (event.notify == 10 || event.notify == 60)))
        return wrong("notify");
    return event;
}

QString AgendaFile::path(const QString &library)
{
    return library + QStringLiteral("/events.json");
}

QList<AgendaEvent> AgendaFile::parse(const QByteArray &json)
{
    QList<AgendaEvent> events;
    const QJsonArray array = QJsonDocument::fromJson(json).object().value(QStringLiteral("events")).toArray();
    for (const QJsonValue &value : array)
        if (const auto event = AgendaEvent::fromJson(value.toObject()); event && !event->id.isEmpty())
            events.append(*event);
    return events;
}

QByteArray AgendaFile::serialize(const QList<AgendaEvent> &events)
{
    QJsonArray array;
    for (const AgendaEvent &event : events)
        array.append(event.toJson());
    return QJsonDocument(QJsonObject{{QStringLiteral("version"), 1}, {QStringLiteral("events"), array}}).toJson();
}
