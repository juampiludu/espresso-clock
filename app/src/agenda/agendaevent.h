// SPDX-License-Identifier: MIT
#pragma once

#include <QDateTime>
#include <QJsonObject>
#include <QList>
#include <QString>

#include <optional>

// Something on the calendar: an event, a reminder or a birthday, once or
// repeated. Changing it changes every repetition: there are no exceptions.
//
// In JSON (events.json and the service's API):
//   {"id": "3f9c…", "kind": "event" | "reminder" | "birthday", "title": "Dentista",
//    "date": "2027-01-15", "time": "15:30" (without it: the whole day),
//    "repeat": "never" | "daily" | "weekly" | "monthly" | "yearly",
//    "notify": 0 | 10 | 60 | 1440 (minutes before) | -1 (do not)}
struct AgendaEvent
{
    enum Kind { Event, Reminder, Birthday };
    enum Repeat { Never, Daily, Weekly, Monthly, Yearly };

    static constexpr int kMaxTitle = 80;
    static constexpr int kMaxEvents = 500;
    static constexpr int kNoNotice = -1;
    // When something that lasts the whole day is announced.
    static constexpr int kAllDayHour = 9;

    QString id;
    Kind kind = Event;
    QString title;
    QDate date; // the first time
    QTime time; // invalid: the whole day
    Repeat repeat = Never;
    int notify = kNoNotice;

    bool isAllDay() const { return !time.isValid(); }

    // The first day it happens, from `from` on; invalid: never again. A month
    // without that day uses its last one: the 31st is the 30th in April, and a
    // birthday on February 29 is the 28th in most years.
    QDate next(const QDate &from) const;
    bool occursOn(const QDate &day) const { return next(day) == day; }
    // Over for more than a year: the service throws it away. What repeats never is.
    bool isOld(const QDate &today) const { return repeat == Never && date < today.addYears(-1); }
    // When to announce that day's repetition; invalid: it is not announced.
    QDateTime noticeTime(const QDate &day) const;

    QJsonObject toJson() const;
    // Checks everything; `error` gets the name of the field that is wrong. The
    // id is not required here.
    static std::optional<AgendaEvent> fromJson(const QJsonObject &json, QString *error = nullptr);
};

// events.json, in the library of espresso-photos.
namespace AgendaFile {
QString path(const QString &library);
// Leaves out what it cannot read.
QList<AgendaEvent> parse(const QByteArray &json);
QByteArray serialize(const QList<AgendaEvent> &events);
} // namespace AgendaFile
