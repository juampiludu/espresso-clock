// SPDX-License-Identifier: MIT
// The calendar: when an event happens, the holidays of the official file and of
// the law, the daily check against a fake server, and the announcements.
#include "agenda.h"
#include "holidaycalendar.h"
#include "holidayfetcher.h"

#include <QDir>
#include <QHttpServer>
#include <QJsonDocument>
#include <QSaveFile>
#include <QSignalSpy>
#include <QTcpServer>
#include <QTemporaryDir>
#include <QTest>

using HolidayCalendar::Holiday;

namespace {
QDate day(const char *iso)
{
    return QDate::fromString(QLatin1String(iso), Qt::ISODate);
}
QDateTime at(const char *iso)
{
    return QDateTime::fromString(QLatin1String(iso), Qt::ISODate);
}
QByteArray officialFile()
{
    QFile file(QFINDTESTDATA("../dev/holidays-2026.json"));
    return file.open(QIODevice::ReadOnly) ? file.readAll() : QByteArray();
}
AgendaEvent make(const char *id, AgendaEvent::Kind kind, const char *date, const char *time = "",
                 AgendaEvent::Repeat repeat = AgendaEvent::Never, int notify = AgendaEvent::kNoNotice)
{
    AgendaEvent event;
    event.id = QLatin1String(id);
    event.kind = kind;
    event.title = QLatin1String(id);
    event.date = day(date);
    event.time = QTime::fromString(QLatin1String(time), "HH:mm");
    event.repeat = repeat;
    event.notify = notify;
    return event;
}
// "15/2 Carnaval"
QStringList list(const QList<Holiday> &holidays)
{
    QStringList lines;
    for (const Holiday &holiday : holidays)
        lines.append(holiday.date.toString("d/M ") + holiday.name);
    return lines;
}
} // namespace

class TestAgenda : public QObject
{
    Q_OBJECT

    std::unique_ptr<QTemporaryDir> m_dir;

    // As the service does: a new file renamed over the old one.
    void write(const QList<AgendaEvent> &events)
    {
        QSaveFile file(AgendaFile::path(m_dir->path()));
        QVERIFY(file.open(QIODevice::WriteOnly));
        file.write(AgendaFile::serialize(events));
        QVERIFY(file.commit());
    }
    static QStringList titles(const QVariantList &rows)
    {
        QStringList list;
        for (const QVariant &row : rows)
            list.append(row.toMap()["title"].toString() + " | "
                        + row.toMap()["when"].toString().replace(QChar(0xA0), u' '));
        return list;
    }
    static QString noticeOf(const Agenda &agenda)
    {
        return agenda.notice()["title"].toString() + " | "
            + agenda.notice()["when"].toString().replace(QChar(0xA0), u' ');
    }

private slots:
    void init()
    {
        m_dir = std::make_unique<QTemporaryDir>();
        const QByteArray path = QFile::encodeName(m_dir->path());
        qputenv("ESPRESSO_PHOTOS", path);
        qputenv("ESPRESSO_HOLIDAYS", path);
        qputenv("ESPRESSO_HOLIDAYS_URL", "off");
        qputenv("ESPRESSO_AGENDA_STATE", path + "/agenda.json");
    }

    // ---- Events

    void nextDay_data()
    {
        QTest::addColumn<int>("repeat");
        QTest::addColumn<QDate>("date");
        QTest::addColumn<QDate>("from");
        QTest::addColumn<QDate>("next");
        const auto row = [](const char *name, AgendaEvent::Repeat repeat, const char *date, const char *from,
                            const char *next) {
            QTest::newRow(name) << int(repeat) << day(date) << day(from) << day(next);
        };
        row("before it starts", AgendaEvent::Daily, "2027-01-10", "2027-01-01", "2027-01-10");
        row("once, today", AgendaEvent::Never, "2027-01-10", "2027-01-10", "2027-01-10");
        row("once, over", AgendaEvent::Never, "2027-01-10", "2027-01-11", "");
        row("daily", AgendaEvent::Daily, "2027-01-10", "2027-03-05", "2027-03-05");
        row("weekly, that day", AgendaEvent::Weekly, "2027-01-04", "2027-01-18", "2027-01-18");
        row("weekly, the day after", AgendaEvent::Weekly, "2027-01-04", "2027-01-19", "2027-01-25");
        row("weekly, the day before", AgendaEvent::Weekly, "2027-01-04", "2027-01-17", "2027-01-18");
        row("monthly", AgendaEvent::Monthly, "2027-01-10", "2027-01-11", "2027-02-10");
        row("monthly, across the year", AgendaEvent::Monthly, "2026-12-10", "2026-12-20", "2027-01-10");
        row("the 31st in February", AgendaEvent::Monthly, "2027-01-31", "2027-02-01", "2027-02-28");
        row("the 31st in March again", AgendaEvent::Monthly, "2027-01-31", "2027-03-01", "2027-03-31");
        row("the 31st in April", AgendaEvent::Monthly, "2027-01-31", "2027-04-30", "2027-04-30");
        row("yearly", AgendaEvent::Yearly, "1990-05-20", "2027-05-21", "2028-05-20");
        row("February 29", AgendaEvent::Yearly, "2024-02-29", "2027-01-01", "2027-02-28");
        row("February 29, leap", AgendaEvent::Yearly, "2024-02-29", "2027-03-01", "2028-02-29");
    }
    void nextDay()
    {
        QFETCH(int, repeat);
        QFETCH(QDate, date);
        QFETCH(QDate, from);
        QFETCH(QDate, next);
        AgendaEvent event;
        event.date = date;
        event.repeat = AgendaEvent::Repeat(repeat);
        QCOMPARE(event.next(from), next);
        QCOMPARE(event.occursOn(from), next == from);
    }

    void eventJson()
    {
        const AgendaEvent event = make("a1", AgendaEvent::Reminder, "2027-01-15", "21:00", AgendaEvent::Weekly, 10);
        const auto again = AgendaFile::parse(AgendaFile::serialize({event}));
        QCOMPARE(again.size(), 1);
        QCOMPARE(again[0].toJson(), event.toJson());
        QVERIFY(AgendaFile::parse("not json").isEmpty());
    }

    void badEvents_data()
    {
        QTest::addColumn<QByteArray>("change");
        QTest::addColumn<QString>("wrong"); // empty: it is fine
        QTest::newRow("fine") << QByteArray(R"({})") << "";
        QTest::newRow("kind") << QByteArray(R"({"kind": "party"})") << "kind";
        QTest::newRow("no title") << QByteArray(R"({"title": "  \n "})") << "title";
        QTest::newRow("long title") << "{\"title\": \"" + QByteArray(81, 'a') + "\"}" << "title";
        QTest::newRow("date") << QByteArray(R"({"date": "2027-02-30"})") << "date";
        QTest::newRow("far date") << QByteArray(R"({"date": "9999-01-01"})") << "date";
        QTest::newRow("time") << QByteArray(R"({"time": "25:00"})") << "time";
        QTest::newRow("repeat") << QByteArray(R"({"repeat": 3})") << "repeat";
        QTest::newRow("notify") << QByteArray(R"({"notify": 7})") << "notify";
        QTest::newRow("whole day, 10 minutes before") << QByteArray(R"({"time": null, "notify": 10})") << "notify";
        QTest::newRow("whole day, the day before") << QByteArray(R"({"time": null, "notify": 1440})") << "";
    }
    void badEvents()
    {
        QFETCH(QByteArray, change);
        QFETCH(QString, wrong);
        QJsonObject json = make("a", AgendaEvent::Event, "2027-01-15", "15:30").toJson();
        const QJsonObject changes = QJsonDocument::fromJson(change).object();
        for (auto it = changes.begin(); it != changes.end(); ++it)
            json[it.key()] = it.value();
        QString error;
        QCOMPARE(AgendaEvent::fromJson(json, &error).has_value(), wrong.isEmpty());
        QCOMPARE(error, wrong);
    }

    void birthdaysAreYearly()
    {
        QJsonObject json = make("a", AgendaEvent::Birthday, "1990-05-20", "15:30").toJson();
        json["title"] = QString::fromUtf8("  Ana \n 🎂\u202E ");
        const auto event = AgendaEvent::fromJson(json);
        QVERIFY(event);
        QCOMPARE(event->repeat, AgendaEvent::Yearly);
        QVERIFY(event->isAllDay());
        QCOMPARE(event->title, QString::fromUtf8("Ana 🎂"));
    }

    // ---- Holidays

    void officialHolidays()
    {
        const auto holidays = HolidayCalendar::parse(officialFile(), 2026, QStringLiteral("Córdoba"));
        QVERIFY(holidays);
        QCOMPARE(list(*holidays),
                 (QStringList{"1/1 Año Nuevo", "16/2 Carnaval", "17/2 Carnaval", "23/3 Puente turístico",
                              "24/3 Día de la Memoria", "2/4 Día de Malvinas", "3/4 Viernes Santo",
                              "1/5 Día del Trabajador", "25/5 Revolución de Mayo",
                              "15/6 Paso a la Inmortalidad de Güemes", "20/6 Día de la Bandera",
                              "9/7 Día de la Independencia", "10/7 Puente turístico",
                              "17/8 Paso a la Inmortalidad de San Martín", "12/10 Día de la Raza",
                              "9/11 Visita de Su Santidad el Papa León XIV",
                              "10/11 Visita de Su Santidad el Papa León XIV", "23/11 Soberanía Nacional",
                              "7/12 Puente turístico", "8/12 Inmaculada Concepción", "25/12 Navidad"}));
        QCOMPARE(holidays->at(16).detail, "Feriado en Córdoba");
        QCOMPARE(holidays->at(18).detail, "Día no laborable");
        QVERIFY(!HolidayCalendar::parse(officialFile(), 2027, {})); // it only has January 1
        QVERIFY(!HolidayCalendar::parse("<html>", 2026, {}));
    }

    void easter()
    {
        QCOMPARE(HolidayCalendar::easter(2025), day("2025-04-20"));
        QCOMPARE(HolidayCalendar::easter(2026), day("2026-04-05"));
        QCOMPARE(HolidayCalendar::easter(2027), day("2027-03-28"));
        QCOMPARE(HolidayCalendar::easter(2038), day("2038-04-25")); // the latest possible
    }

    // The law's dates are the official ones of 2026, without bridges and visits.
    void holidaysByLaw()
    {
        QStringList official;
        const auto file = HolidayCalendar::parse(officialFile(), 2026, {});
        QVERIFY(file);
        for (const Holiday &h : *file)
            if (!h.name.contains("Puente") && !h.name.contains("Papa"))
                official.append(h.date.toString(Qt::ISODate));
        QStringList law;
        for (const Holiday &h : HolidayCalendar::byLaw(2026))
            law.append(h.date.toString(Qt::ISODate));
        QCOMPARE(law, official);

        const QList<Holiday> next = HolidayCalendar::byLaw(2027);
        QCOMPARE(list(next),
                 (QStringList{"1/1 Año Nuevo", "8/2 Carnaval", "9/2 Carnaval", "24/3 Día de la Memoria",
                              "26/3 Viernes Santo", "2/4 Día de Malvinas", "1/5 Día del Trabajador",
                              "25/5 Revolución de Mayo", "20/6 Día de la Bandera",
                              "21/6 Paso a la Inmortalidad de Güemes", "9/7 Día de la Independencia",
                              "16/8 Paso a la Inmortalidad de San Martín",
                              "11/10 Día del Respeto a la Diversidad Cultural", "20/11 Soberanía Nacional",
                              "8/12 Inmaculada Concepción", "25/12 Navidad"}));
        QVERIFY(next.at(13).detail.contains("Puede cambiar")); // a Saturday
    }

    void dailyCheck()
    {
        QCOMPARE(HolidayFetcher::lastCheckTime(at("2027-01-02T05:59")), at("2027-01-01T06:00"));
        QCOMPARE(HolidayFetcher::lastCheckTime(at("2027-01-02T06:00")), at("2027-01-02T06:00"));

        QHttpServer server;
        auto tcp = std::make_unique<QTcpServer>();
        QVERIFY(tcp->listen(QHostAddress::LocalHost));
        const quint16 port = tcp->serverPort();
        QVERIFY(server.bind(tcp.release()));
        QStringList asked;
        bool broken = false;
        server.route("/<arg>", this, [&](const QString &year, const QHttpServerRequest &request) -> QHttpServerResponse {
            const QByteArray etag = request.value("If-None-Match");
            asked.append(year + (etag.isEmpty() ? "" : "*"));
            if (broken)
                return QHttpServerResponse::StatusCode::InternalServerError;
            if (year != "2026")
                return QHttpServerResponse::StatusCode::NotFound;
            if (etag == "\"v1\"")
                return QHttpServerResponse::StatusCode::NotModified;
            QHttpServerResponse response("application/json", officialFile());
            QHttpHeaders headers = response.headers();
            headers.append("ETag", "\"v1\"");
            response.setHeaders(headers);
            return response;
        });
        const QString address = QStringLiteral("http://127.0.0.1:%1/%2").arg(port).arg("%1");
        const auto round = [&](HolidayFetcher &fetcher, const char *now) {
            asked.clear();
            fetcher.tick(at(now));
            [&] { QTRY_VERIFY(!fetcher.busy()); }();
            return asked.join(' ');
        };

        HolidayFetcher fetcher(address, m_dir->path());
        QSignalSpy changed(&fetcher, &HolidayFetcher::changed);
        // This year, the next one, and the last one while it is missing.
        QCOMPARE(round(fetcher, "2027-01-01T16:00"), "2027 2028 2026");
        QCOMPARE(changed.count(), 1);
        QCOMPARE(changed[0][0].toInt(), 2026);
        QFile saved(HolidayFetcher::filePath(m_dir->path(), 2026));
        QVERIFY(saved.open(QIODevice::ReadOnly));
        QCOMPARE(saved.readAll(), officialFile());
        // Not again until six in the morning.
        QCOMPARE(round(fetcher, "2027-01-01T16:01"), "");
        QCOMPARE(round(fetcher, "2027-01-02T05:59"), "");
        QCOMPARE(round(fetcher, "2027-01-02T06:00"), "2027 2028");

        // A failure: again in 1, 2, 4 minutes, and at once with the network.
        broken = true;
        QTest::ignoreMessage(QtWarningMsg, QRegularExpression("holidays: could not get"));
        QTest::ignoreMessage(QtWarningMsg, QRegularExpression("holidays: could not get"));
        QCOMPARE(round(fetcher, "2027-01-03T06:00"), "2027 2028");
        QCOMPARE(round(fetcher, "2027-01-03T06:00:30"), "");
        broken = false;
        fetcher.setOnline(false);
        QCOMPARE(round(fetcher, "2027-01-03T06:01"), "");
        asked.clear();
        fetcher.setOnline(true);
        QTRY_COMPARE(asked.join(' '), "2027 2028");
        QTRY_VERIFY(!fetcher.busy());
        QCOMPARE(round(fetcher, "2027-01-03T06:02"), "");

        // What it has is asked for with its ETag: 304, and nothing changes.
        HolidayFetcher another(address, m_dir->path());
        QSignalSpy unchanged(&another, &HolidayFetcher::changed);
        QCOMPARE(round(another, "2026-12-31T16:00"), "2026* 2027 2025");
        QCOMPARE(unchanged.count(), 0);
    }

    // ---- What QML sees

    void daysAndMarks()
    {
        QFile::copy(QFINDTESTDATA("../dev/holidays-2026.json"), HolidayFetcher::filePath(m_dir->path(), 2026));
        write({make("Ana", AgendaEvent::Birthday, "1990-12-25", "", AgendaEvent::Yearly),
               make("Basura", AgendaEvent::Reminder, "2026-12-04", "21:00", AgendaEvent::Weekly),
               make("Brindis", AgendaEvent::Event, "2026-12-25", "13:30")});
        Agenda agenda;
        QCOMPARE(titles(agenda.day(at("2026-12-25T00:00"))),
                 (QStringList{"Navidad | Feriado nacional", "Brindis | 13:30", "Basura | Recordatorio · 21:00",
                              "Ana | Cumpleaños"}));
        agenda.setHour24(false);
        QCOMPARE(titles(agenda.day(at("2026-12-25T00:00"))).at(1), "Brindis | 1:30 p. m.");

        const QVariantMap marks = agenda.marks(at("2026-11-30T00:00"), 42);
        QCOMPARE(marks.keys(), (QStringList{"2026-12-11", "2026-12-18", "2026-12-25", "2026-12-4", "2026-12-7",
                                            "2026-12-8", "2027-1-1", "2027-1-8"}));
        QCOMPARE(marks["2026-12-25"].toMap(), (QVariantMap{{"holiday", true}, {"event", true}}));
        QCOMPARE(marks["2026-12-7"].toMap(), (QVariantMap{{"holiday", true}, {"event", false}}));
        QCOMPARE(marks["2027-1-1"].toMap(), (QVariantMap{{"holiday", true}, {"event", true}})); // by law

        agenda.setNow(at("2026-12-25T23:59"));
        QCOMPARE(agenda.holiday(), "Navidad");
        QSignalSpy changed(&agenda, &Agenda::holidayChanged);
        agenda.setNow(at("2026-12-26T00:00"));
        QCOMPARE(agenda.holiday(), "");
        QCOMPARE(changed.count(), 1);
    }

    void todayFollowsTheFile()
    {
        Agenda agenda;
        agenda.setNow(at("2027-01-04T14:00"));
        QVERIFY(agenda.today().isEmpty());
        write({make("Ana", AgendaEvent::Birthday, "1990-01-04", "", AgendaEvent::Yearly),
               make("Cena", AgendaEvent::Event, "2027-01-04", "21:00"),
               make("Dentista", AgendaEvent::Event, "2027-01-04", "15:30"),
               make("Ayer", AgendaEvent::Event, "2027-01-03", "15:30")});
        QTRY_COMPARE(titles(agenda.today()),
                     (QStringList{"Dentista | 15:30", "Cena | 21:00", "Ana | Cumpleaños"}));
        // It stays for an hour after it starts.
        agenda.setNow(at("2027-01-04T16:29"));
        QCOMPARE(agenda.today().size(), 3);
        agenda.setNow(at("2027-01-04T16:30"));
        QCOMPARE(titles(agenda.today()).constFirst(), "Cena | 21:00");
        agenda.setNow(at("2027-01-05T00:00"));
        QVERIFY(agenda.today().isEmpty());
    }

    void announces()
    {
        write({make("Dentista", AgendaEvent::Event, "2027-01-04", "15:30", AgendaEvent::Never, 10),
               make("Ana", AgendaEvent::Birthday, "1990-01-05", "", AgendaEvent::Yearly, 1440),
               make("Callado", AgendaEvent::Event, "2027-01-04", "15:20")});
        Agenda agenda;
        QSignalSpy announced(&agenda, &Agenda::announced);
        agenda.setNow(at("2027-01-04T08:59"));
        QVERIFY(agenda.notice().isEmpty());
        agenda.setNow(at("2027-01-04T09:00"));
        QCOMPARE(noticeOf(agenda), "Ana | Cumpleaños · Mañana");
        agenda.finish();
        QVERIFY(agenda.notice().isEmpty());
        agenda.setNow(at("2027-01-04T15:19"));
        QVERIFY(agenda.notice().isEmpty());
        agenda.setNow(at("2027-01-04T15:20"));
        QCOMPARE(noticeOf(agenda), "Dentista | Evento · 15:30");
        agenda.snooze();
        QVERIFY(agenda.notice().isEmpty());
        agenda.setNow(at("2027-01-04T15:29"));
        QVERIFY(agenda.notice().isEmpty());
        agenda.setNow(at("2027-01-04T15:30"));
        QCOMPARE(noticeOf(agenda), "Dentista | Evento · 15:30");
        QCOMPARE(announced.count(), 3);
        agenda.setNow(at("2027-01-04T15:31")); // still there, but not new
        QCOMPARE(announced.count(), 3);
        // Deleted from the phone: its announcement goes too.
        write({});
        QTRY_VERIFY(agenda.notice().isEmpty());
    }

    void announcementsSurviveARestart()
    {
        write({make("Basura", AgendaEvent::Reminder, "2027-01-01", "21:00", AgendaEvent::Daily, 0)});
        {
            Agenda agenda;
            agenda.setNow(at("2027-01-04T20:59"));
            agenda.setNow(at("2027-01-04T21:00"));
            QVERIFY(!agenda.notice().isEmpty());
        }
        {
            Agenda agenda;
            agenda.setNow(at("2027-01-04T21:05"));
            QCOMPARE(noticeOf(agenda), "Basura | Recordatorio · 21:00"); // not answered yet
            agenda.finish();
        }
        {
            Agenda agenda;
            agenda.setNow(at("2027-01-04T21:10"));
            QVERIFY(agenda.notice().isEmpty()); // answered
        }
        {
            Agenda agenda; // off at 21:00 the next day
            agenda.setNow(at("2027-01-06T02:00"));
            QCOMPARE(noticeOf(agenda), "Basura | Recordatorio · Ayer, 21:00");
        }
        {
            Agenda agenda; // back after a week: one, not seven, and it is late for it
            agenda.setNow(at("2027-01-14T12:00"));
            QVERIFY(agenda.notice().isEmpty());
            agenda.setNow(at("2027-01-14T21:00"));
            QCOMPARE(noticeOf(agenda), "Basura | Recordatorio · 21:00");
            agenda.setNow(at("2027-01-15T21:00"));
            agenda.finish();
            QVERIFY(agenda.notice().isEmpty());
        }
    }

    // A reminder is a task; an event only happens.
    void listoMarksOnlyRemindersAsDone()
    {
        const auto events = [](const char *time) {
            return QList{make("Basura", AgendaEvent::Reminder, "2027-01-04", time, AgendaEvent::Daily, 0),
                         make("Dentista", AgendaEvent::Event, "2027-01-04", "21:30", AgendaEvent::Never, 10),
                         make("Regalo", AgendaEvent::Reminder, "2027-01-05", "20:00", AgendaEvent::Never, 1440)};
        };
        write(events("21:00"));
        {
            Agenda agenda;
            agenda.setNow(at("2027-01-04T19:59"));
            agenda.setNow(at("2027-01-04T20:00"));
            QCOMPARE(noticeOf(agenda), "Regalo | Recordatorio · Mañana, 20:00");
            agenda.finish(); // known, not done: it is for tomorrow
            agenda.setNow(at("2027-01-04T21:00"));
            QCOMPARE(agenda.today().size(), 2);
            const int revision = agenda.revision();
            agenda.finish();
            QVERIFY(agenda.revision() > revision);
            QCOMPARE(titles(agenda.today()), QStringList{"Dentista | 21:30"});
            agenda.setNow(at("2027-01-04T21:20"));
            QCOMPARE(noticeOf(agenda), "Dentista | Evento · 21:30");
            agenda.finish();
            QCOMPARE(titles(agenda.today()), QStringList{"Dentista | 21:30"}); // still to come
        }
        Agenda agenda; // remembered
        agenda.setNow(at("2027-01-04T21:25"));
        QVERIFY(agenda.notice().isEmpty());
        QCOMPARE(titles(agenda.day(at("2027-01-04T00:00"))),
                 (QStringList{"Basura | Hecho · 21:00", "Dentista | 21:30"}));
        QCOMPARE(titles(agenda.day(at("2027-01-05T00:00"))), // and tomorrow's are not
                 (QStringList{"Regalo | Recordatorio · 20:00", "Basura | Recordatorio · 21:00"}));
        // Moved to a later time that day: to do again.
        write(events("23:00"));
        QTRY_COMPARE(titles(agenda.today()).last(), "Basura | Recordatorio · 23:00");
    }

    void aReminderIsDoneByHand()
    {
        write({make("Basura", AgendaEvent::Reminder, "2027-01-04", "21:00", AgendaEvent::Daily, 0),
               make("Dentista", AgendaEvent::Event, "2027-01-04", "22:00", AgendaEvent::Never, 0)});
        Agenda agenda;
        agenda.setNow(at("2027-01-04T20:00"));
        // Before its time: then it is not announced.
        agenda.toggleDone("Basura", at("2027-01-04T00:00"));
        QCOMPARE(titles(agenda.today()), QStringList{"Dentista | 22:00"});
        agenda.setNow(at("2027-01-04T21:00"));
        QVERIFY(agenda.notice().isEmpty());
        // By mistake: back, without announcing it late.
        agenda.toggleDone("Basura", at("2027-01-04T00:00"));
        QCOMPARE(agenda.today().size(), 2);
        agenda.setNow(at("2027-01-04T21:01"));
        QVERIFY(agenda.notice().isEmpty());
        // While its notice is on screen: that is an answer.
        agenda.setNow(at("2027-01-05T21:00"));
        QVERIFY(!agenda.notice().isEmpty());
        agenda.toggleDone("Basura", at("2027-01-05T00:00"));
        QVERIFY(agenda.notice().isEmpty());
        // Nothing else can be done.
        const int revision = agenda.revision();
        agenda.toggleDone("Dentista", at("2027-01-04T00:00"));
        agenda.toggleDone("Basura", at("2027-01-01T00:00"));
        agenda.toggleDone("none", at("2027-01-04T00:00"));
        QCOMPARE(agenda.revision(), revision);
    }

    void aWrongDateAnnouncesNothing()
    {
        write({make("Basura", AgendaEvent::Reminder, "2020-01-01", "21:00", AgendaEvent::Daily, 0)});
        Agenda agenda;
        agenda.setNow(at("2030-05-05T20:00")); // before the network corrects it
        agenda.setNow(at("2027-01-04T20:59"));
        QVERIFY(agenda.notice().isEmpty());
        agenda.setNow(at("2027-01-04T21:00"));
        QVERIFY(!agenda.notice().isEmpty());
    }
};

QTEST_GUILESS_MAIN(TestAgenda)
#include "tst_agenda.moc"
