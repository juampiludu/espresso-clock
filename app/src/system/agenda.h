// SPDX-License-Identifier: MIT
#pragma once

#include "agendaevent.h"
#include "holidaycalendar.h"

#include <QDateTime>
#include <QFileSystemWatcher>
#include <QHash>
#include <QObject>
#include <QQmlEngine>
#include <QTimer>
#include <QVariantList>

class HolidayFetcher;

// The calendar for QML: the holidays (HolidayFetcher, HolidayCalendar) and the
// events, which are added from the web page and kept by espresso-photos. This
// only reads them, and decides when to announce them.
//
// Main moves `now` once a minute (Clock.now): no timer of its own, so an
// announcement comes with the change of the minute and never wakes the tablet
// by itself.
//
// An announcement (`notice`) stays until it is answered, or for a day. What is
// waiting is kept on disk, so a restart neither loses nor repeats it; what
// should have been announced while the tablet was off, up to twelve hours
// before, comes up late.
//
// A reminder is a task: "Listo", or a tap in the calendar, marks that day's as
// done, and then it is not announced. It leaves the
// clock page and has a tick in the calendar. The events are not: there it only
// means that the notice was read. This is kept here too, for a year.
//
// Development:
//   ESPRESSO_PHOTOS          the library with events.json
//   ESPRESSO_HOLIDAYS        the directory of the holiday files
//                            (default: /var/cache/espresso-clock)
//   ESPRESSO_HOLIDAYS_URL    the address, %1 is the year; off: no network
//   ESPRESSO_AGENDA_STATE    (default: /var/lib/espresso-clock/agenda.json)
class Agenda : public QObject
{
    Q_OBJECT
    QML_ELEMENT
    QML_SINGLETON
    Q_PROPERTY(QDateTime now READ now WRITE setNow NOTIFY nowChanged)
    Q_PROPERTY(bool hour24 READ hour24 WRITE setHour24 NOTIFY hour24Changed)
    Q_PROPERTY(bool online READ online WRITE setOnline NOTIFY onlineChanged)
    // Goes up when the events or the holidays change, see day() and marks().
    Q_PROPERTY(int revision READ revision NOTIFY revisionChanged)
    // What is left of today for the clock page, the next one first: day() rows.
    Q_PROPERTY(QVariantList today READ today NOTIFY todayChanged)
    // Today's holiday, "" on any other day.
    Q_PROPERTY(QString holiday READ holiday NOTIFY holidayChanged)
    // The announcement on screen: {kind, icon, title, when}; empty: none.
    Q_PROPERTY(QVariantMap notice READ notice NOTIFY noticeChanged)

public:
    explicit Agenda(QObject *parent = nullptr);

    QDateTime now() const { return m_now; }
    void setNow(const QDateTime &now);
    bool hour24() const { return m_hour24; }
    void setHour24(bool hour24);
    bool online() const { return m_online; }
    void setOnline(bool online);
    int revision() const { return m_revision; }
    QVariantList today() const { return m_today; }
    QString holiday() const { return m_holiday; }
    QVariantMap notice() const { return m_notice; }

    // The holidays and events of a day: [{kind, icon, title, when}], with kind
    // holiday, event, reminder or birthday, and the id of an event and whether
    // it is done. `revision` and `hour24` are not
    // used: passing the properties makes a binding follow them.
    Q_INVOKABLE QVariantList day(const QDateTime &date, int revision = 0, bool hour24 = true) const;
    // The days with something, from `first` on: {"2027-1-15": {holiday, event}}.
    // Months from 1.
    Q_INVOKABLE QVariantMap marks(const QDateTime &first, int days, int revision = 0) const;

    Q_INVOKABLE void finish(); // read; a reminder: done
    // A reminder, done that day or not.
    Q_INVOKABLE void toggleDone(const QString &id, const QDateTime &date);
    Q_INVOKABLE void snooze(); // again in ten minutes

signals:
    void nowChanged();
    void hour24Changed();
    void onlineChanged();
    void revisionChanged();
    void todayChanged();
    void holidayChanged();
    void noticeChanged();
    void announced(); // something new to read

private:
    struct Waiting {
        QString id;
        QDate day;     // the repetition it is about
        QDateTime due; // from when it is shown
    };

    struct Done {
        QString id;
        QDateTime at; // with the time: moved to a later one, it is not done
    };

    void readEvents();
    bool isDone(const AgendaEvent &event, const QDate &day) const;
    void setDone(const AgendaEvent &event, const QDate &day, bool done);
    const QList<HolidayCalendar::Holiday> &holidays(int year) const;
    const AgendaEvent *event(const QString &id) const;
    QVariantMap row(const AgendaEvent &event, const QDate &day) const;
    void collect(); // what has to be announced since the last time
    void update();  // today and notice
    void loadState();
    void saveState() const;

    const QString m_library;
    const QString m_holidayDir;
    const QString m_statePath;
    HolidayFetcher *m_fetcher = nullptr;
    QFileSystemWatcher m_watcher;
    QTimer m_settle;

    QDateTime m_now;
    bool m_hour24 = true;
    bool m_online = true;
    int m_revision = 0;
    QByteArray m_file; // events.json, to tell a real change
    QList<AgendaEvent> m_events;
    mutable QHash<int, QList<HolidayCalendar::Holiday>> m_holidays; // by year
    QVariantList m_today;
    QString m_holiday;
    QVariantMap m_notice;
    QDateTime m_seen; // everything up to here was announced
    QList<Waiting> m_waiting;
    QList<Done> m_done;
};
