// SPDX-License-Identifier: MIT
#include "agenda.h"

#include "holidayfetcher.h"
#include "timeformat.h"

#include <QFile>
#include <QJsonArray>
#include <QJsonDocument>
#include <QJsonObject>
#include <QSaveFile>

#include <algorithm>

namespace {
constexpr int kSettleMs = 100;
constexpr qint64 kLookBackSecs = 12 * 3600;  // announced late, at most
constexpr qint64 kForgetSecs = 24 * 3600;    // nobody answered
constexpr qint64 kSnoozeSecs = 10 * 60;
constexpr qint64 kStaysSecs = 3600;          // on the clock page, after it starts
constexpr int kDoneDays = 366;               // remembered
constexpr int kLongestNoticeDays = 1;        // "the day before"
// Where the clock is: Mendiolaza (see Weather).
const QString kProvince = QStringLiteral("Córdoba");

QString kindName(AgendaEvent::Kind kind)
{
    switch (kind) {
    case AgendaEvent::Reminder: return QStringLiteral("reminder");
    case AgendaEvent::Birthday: return QStringLiteral("birthday");
    default: return QStringLiteral("event");
    }
}

QString label(AgendaEvent::Kind kind)
{
    switch (kind) {
    case AgendaEvent::Reminder: return QStringLiteral("Recordatorio");
    case AgendaEvent::Birthday: return QStringLiteral("Cumpleaños");
    default: return QStringLiteral("Evento");
    }
}

QString icon(AgendaEvent::Kind kind)
{
    switch (kind) {
    case AgendaEvent::Reminder: return QStringLiteral("bell");
    case AgendaEvent::Birthday: return QStringLiteral("cake");
    default: return QStringLiteral("calendar");
    }
}

QDateTime startOf(const AgendaEvent &event, const QDate &day)
{
    return QDateTime(day, event.isAllDay() ? QTime(0, 0) : event.time);
}

// By time; the whole-day ones, last.
bool earlier(const AgendaEvent *a, const AgendaEvent *b)
{
    if (a->isAllDay() != b->isAllDay())
        return b->isAllDay();
    return a->time < b->time;
}
} // namespace

Agenda::Agenda(QObject *parent)
    : QObject(parent),
      m_library(qEnvironmentVariable("ESPRESSO_PHOTOS", QStringLiteral("/var/lib/espresso-photos"))),
      m_holidayDir(qEnvironmentVariable("ESPRESSO_HOLIDAYS", QStringLiteral("/var/cache/espresso-clock"))),
      m_statePath(qEnvironmentVariable("ESPRESSO_AGENDA_STATE", QStringLiteral("/var/lib/espresso-clock/agenda.json")))
{
    const QString address = qEnvironmentVariable(
        "ESPRESSO_HOLIDAYS_URL",
        QStringLiteral("https://www.argentina.gob.ar/sites/default/files/holidays-%1-es.json"));
    if (address != QLatin1String("off")) {
        m_fetcher = new HolidayFetcher(address, m_holidayDir, this);
        connect(m_fetcher, &HolidayFetcher::changed, this, [this](int year) {
            m_holidays.remove(year);
            update();
            ++m_revision;
            emit revisionChanged();
        });
    }
    // The service renames a new file over the old one: watch the directory.
    m_settle.setSingleShot(true);
    m_settle.setInterval(kSettleMs);
    connect(&m_settle, &QTimer::timeout, this, &Agenda::readEvents);
    connect(&m_watcher, &QFileSystemWatcher::directoryChanged, &m_settle, qOverload<>(&QTimer::start));
    loadState();
    readEvents();
}

void Agenda::setNow(const QDateTime &now)
{
    if (!now.isValid() || now == m_now)
        return;
    m_now = now;
    if (m_watcher.directories().isEmpty())
        readEvents(); // the library was not there yet
    collect();
    update();
    emit nowChanged();
    if (m_fetcher)
        m_fetcher->tick(now);
}

void Agenda::setHour24(bool hour24)
{
    if (hour24 == m_hour24)
        return;
    m_hour24 = hour24;
    update();
    emit hour24Changed();
}

void Agenda::setOnline(bool online)
{
    if (online == m_online)
        return;
    m_online = online;
    if (m_fetcher)
        m_fetcher->setOnline(online);
    emit onlineChanged();
}

void Agenda::readEvents()
{
    if (m_watcher.directories().isEmpty() && QFile::exists(m_library))
        m_watcher.addPath(m_library);
    QFile file(AgendaFile::path(m_library));
    const QByteArray json = file.open(QIODevice::ReadOnly) ? file.readAll() : QByteArray();
    if (json == m_file)
        return; // show.json changed, not this
    m_file = json;
    m_events = AgendaFile::parse(json);
    ++m_revision;
    update();
    emit revisionChanged();
}

const QList<HolidayCalendar::Holiday> &Agenda::holidays(int year) const
{
    const auto known = m_holidays.constFind(year);
    if (known != m_holidays.constEnd())
        return *known;
    QFile file(HolidayFetcher::filePath(m_holidayDir, year));
    const auto official = file.open(QIODevice::ReadOnly)
        ? HolidayCalendar::parse(file.readAll(), year, kProvince) : std::nullopt;
    return *m_holidays.insert(year, official ? *official : HolidayCalendar::byLaw(year));
}

const AgendaEvent *Agenda::event(const QString &id) const
{
    const auto it = std::find_if(m_events.begin(), m_events.end(), [&](const AgendaEvent &e) { return e.id == id; });
    return it == m_events.end() ? nullptr : &*it;
}

bool Agenda::isDone(const AgendaEvent &event, const QDate &day) const
{
    return event.kind == AgendaEvent::Reminder
        && std::any_of(m_done.cbegin(), m_done.cend(), [&, at = startOf(event, day)](const Done &done) {
               return done.id == event.id && done.at == at;
           });
}

QVariantMap Agenda::row(const AgendaEvent &event, const QDate &day) const
{
    const bool done = isDone(event, day);
    const QString name = done ? QStringLiteral("Hecho") : label(event.kind);
    const QString time = event.isAllDay() ? QString() : TimeFormat::label(event.time, m_hour24);
    const QString when = event.kind != AgendaEvent::Event
        ? (time.isEmpty() ? name : name + QStringLiteral(" · ") + time)
        : (time.isEmpty() ? QStringLiteral("Todo el día") : time);
    return {{QStringLiteral("kind"), kindName(event.kind)},
            {QStringLiteral("icon"), icon(event.kind)},
            {QStringLiteral("id"), event.id},
            {QStringLiteral("done"), done},
            {QStringLiteral("title"), event.title},
            {QStringLiteral("when"), when},
            // For the clock page, where there is less room.
            {QStringLiteral("time"), time.isEmpty() ? QStringLiteral("Hoy") : time}};
}

QVariantList Agenda::day(const QDateTime &date, int, bool) const
{
    const QDate day = date.toLocalTime().date();
    QVariantList rows;
    for (const HolidayCalendar::Holiday &holiday : holidays(day.year()))
        if (holiday.date == day)
            rows.append(QVariantMap{{QStringLiteral("kind"), QStringLiteral("holiday")},
                                    {QStringLiteral("icon"), QStringLiteral("calendar")},
                                    {QStringLiteral("title"), holiday.name},
                                    {QStringLiteral("when"), holiday.detail}});
    QList<const AgendaEvent *> events;
    for (const AgendaEvent &event : m_events)
        if (event.occursOn(day))
            events.append(&event);
    std::stable_sort(events.begin(), events.end(), earlier);
    for (const AgendaEvent *event : events)
        rows.append(row(*event, day));
    return rows;
}

QVariantMap Agenda::marks(const QDateTime &first, int days, int) const
{
    const QDate from = first.toLocalTime().date();
    const QDate end = from.addDays(days);
    QHash<QDate, std::pair<bool, bool>> found; // holiday, event
    for (int year = from.year(); year <= end.year(); ++year)
        for (const HolidayCalendar::Holiday &holiday : holidays(year))
            if (holiday.date >= from && holiday.date < end)
                found[holiday.date].first = true;
    for (const AgendaEvent &event : m_events)
        for (QDate day = event.next(from); day.isValid() && day < end; day = event.next(day.addDays(1)))
            found[day].second = true;
    QVariantMap marks;
    for (auto it = found.cbegin(); it != found.cend(); ++it)
        marks.insert(it.key().toString(QStringLiteral("yyyy-M-d")),
                     QVariantMap{{QStringLiteral("holiday"), it->first}, {QStringLiteral("event"), it->second}});
    return marks;
}

void Agenda::collect()
{
    // The first time ever, or after a clock that was wrong by days: from now on.
    if (!m_seen.isValid() || m_now.secsTo(m_seen) > 24 * 3600) {
        m_seen = m_now;
        saveState();
        return;
    }
    if (m_now <= m_seen)
        return;
    const QDateTime from = std::max(m_seen, m_now.addSecs(-kLookBackSecs));
    bool found = false;
    for (const AgendaEvent &event : m_events) {
        // The repetitions whose announcement may fall between `from` and now.
        const QDate last = m_now.date().addDays(kLongestNoticeDays);
        for (QDate day = event.next(from.date()); day.isValid() && day <= last; day = event.next(day.addDays(1))) {
            const QDateTime due = event.noticeTime(day);
            if (!due.isValid() || due <= from || due > m_now || isDone(event, day))
                continue;
            // Only the last one: not seven of them after a week away.
            m_waiting.removeIf([&](const Waiting &w) { return w.id == event.id; });
            m_waiting.append({event.id, day, due});
            found = true;
        }
    }
    m_seen = m_now;
    if (found)
        saveState();
}

void Agenda::update()
{
    if (!m_now.isValid())
        return;
    QList<const AgendaEvent *> events;
    for (const AgendaEvent &event : m_events)
        if (event.occursOn(m_now.date()) && !isDone(event, m_now.date())
            && (event.isAllDay() || QDateTime(m_now.date(), event.time).secsTo(m_now) < kStaysSecs))
            events.append(&event);
    std::stable_sort(events.begin(), events.end(), earlier);
    QVariantList today;
    for (const AgendaEvent *event : events)
        today.append(row(*event, m_now.date()));
    if (today != m_today) {
        m_today = today;
        emit todayChanged();
    }

    QStringList names;
    for (const HolidayCalendar::Holiday &holiday : holidays(m_now.date().year()))
        if (holiday.date == m_now.date())
            names.append(holiday.name);
    if (const QString holiday = names.join(QStringLiteral(" · ")); holiday != m_holiday) {
        m_holiday = holiday;
        emit holidayChanged();
    }

    // Deleted or moved to another day in the meantime, or nobody came.
    const auto before = m_waiting.size();
    m_waiting.removeIf([this](const Waiting &w) {
        const AgendaEvent *about = event(w.id);
        return !about || !about->occursOn(w.day) || w.due.secsTo(m_now) > kForgetSecs;
    });
    if (m_waiting.size() != before)
        saveState();

    const auto first = std::find_if(m_waiting.cbegin(), m_waiting.cend(),
                                    [this](const Waiting &w) { return w.due <= m_now; });
    QVariantMap notice;
    if (first != m_waiting.cend()) {
        const AgendaEvent &about = *event(first->id);
        const qint64 away = m_now.date().daysTo(first->day);
        const QString day = away == 1 ? QStringLiteral("Mañana") : away == 0 ? QStringLiteral("Hoy")
            : away == -1 ? QStringLiteral("Ayer") : QString();
        QString when = about.isAllDay() ? day : TimeFormat::label(about.time, m_hour24);
        if (!about.isAllDay() && away != 0 && !day.isEmpty())
            when = day + QStringLiteral(", ") + when;
        notice = {{QStringLiteral("id"), first->id + first->day.toString(Qt::ISODate) + first->due.toString(Qt::ISODate)},
                  {QStringLiteral("kind"), kindName(about.kind)},
                  {QStringLiteral("icon"), icon(about.kind)},
                  {QStringLiteral("title"), about.title},
                  {QStringLiteral("when"), when.isEmpty() ? label(about.kind)
                                                          : label(about.kind) + QStringLiteral(" · ") + when}};
    }
    const bool isNew = !notice.isEmpty() && notice.value(QStringLiteral("id")) != m_notice.value(QStringLiteral("id"));
    if (notice == m_notice)
        return;
    m_notice = notice;
    emit noticeChanged();
    if (isNew)
        emit announced();
}

void Agenda::finish()
{
    const auto first = std::find_if(m_waiting.cbegin(), m_waiting.cend(),
                                    [this](const Waiting &w) { return w.due <= m_now; });
    if (first == m_waiting.cend())
        return;
    const Waiting read = *first;
    m_waiting.erase(first);
    // The day before, "Listo" is only "I know".
    const AgendaEvent *about = event(read.id);
    if (about && about->kind == AgendaEvent::Reminder && read.day <= m_now.date()) {
        setDone(*about, read.day, true);
        return;
    }
    saveState();
    update();
}

void Agenda::toggleDone(const QString &id, const QDateTime &date)
{
    const QDate day = date.toLocalTime().date();
    const AgendaEvent *about = event(id);
    if (about && about->kind == AgendaEvent::Reminder && about->occursOn(day))
        setDone(*about, day, !isDone(*about, day));
}

void Agenda::setDone(const AgendaEvent &event, const QDate &day, bool done)
{
    m_done.removeIf([&, at = startOf(event, day), oldest = m_now.addDays(-kDoneDays)](const Done &d) {
        return d.at < oldest || (d.id == event.id && d.at == at);
    });
    if (done) {
        m_done.append({event.id, startOf(event, day)});
        m_waiting.removeIf([&](const Waiting &w) { return w.id == event.id && w.day == day; });
    }
    saveState();
    update();
    ++m_revision; // the calendar page shows it
    emit revisionChanged();
}

void Agenda::snooze()
{
    const auto first = std::find_if(m_waiting.begin(), m_waiting.end(),
                                    [this](const Waiting &w) { return w.due <= m_now; });
    if (first == m_waiting.end())
        return;
    first->due = m_now.addSecs(kSnoozeSecs);
    saveState();
    update();
}

void Agenda::loadState()
{
    QFile file(m_statePath);
    if (!file.open(QIODevice::ReadOnly))
        return;
    const QJsonObject json = QJsonDocument::fromJson(file.readAll()).object();
    m_seen = QDateTime::fromString(json.value(QStringLiteral("seen")).toString(), Qt::ISODate);
    for (const QJsonValue &value : json.value(QStringLiteral("waiting")).toArray()) {
        const QJsonObject entry = value.toObject();
        const Waiting w{entry.value(QStringLiteral("id")).toString(),
                        QDate::fromString(entry.value(QStringLiteral("day")).toString(), Qt::ISODate),
                        QDateTime::fromString(entry.value(QStringLiteral("due")).toString(), Qt::ISODate)};
        if (w.day.isValid() && w.due.isValid())
            m_waiting.append(w);
    }
    for (const QJsonValue &value : json.value(QStringLiteral("done")).toArray()) {
        const QJsonObject entry = value.toObject();
        const Done done{entry.value(QStringLiteral("id")).toString(),
                        QDateTime::fromString(entry.value(QStringLiteral("at")).toString(), Qt::ISODate)};
        if (done.at.isValid())
            m_done.append(done);
    }
}

void Agenda::saveState() const
{
    QJsonArray waiting;
    for (const Waiting &w : m_waiting)
        waiting.append(QJsonObject{{QStringLiteral("id"), w.id},
                                   {QStringLiteral("day"), w.day.toString(Qt::ISODate)},
                                   {QStringLiteral("due"), w.due.toString(Qt::ISODate)}});
    QJsonArray done;
    for (const Done &d : m_done)
        done.append(QJsonObject{{QStringLiteral("id"), d.id}, {QStringLiteral("at"), d.at.toString(Qt::ISODate)}});
    const QJsonObject json{{QStringLiteral("seen"), m_seen.toString(Qt::ISODate)},
                           {QStringLiteral("waiting"), waiting},
                           {QStringLiteral("done"), done}};
    QSaveFile file(m_statePath);
    if (!file.open(QIODevice::WriteOnly) || file.write(QJsonDocument(json).toJson()) < 0 || !file.commit())
        qWarning("agenda: could not write %s", qPrintable(m_statePath));
}
