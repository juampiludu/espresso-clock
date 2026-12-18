// SPDX-License-Identifier: MIT
#include "weather.h"

#include <QFile>
#include <QJsonArray>
#include <QJsonDocument>
#include <QJsonObject>
#include <QVariantMap>
#include <QtGlobal>

namespace {
constexpr int kReloadMs = 5 * 60 * 1000;
constexpr int kForecastDays = 5;
} // namespace

Weather::Weather(QObject *parent)
    : QObject(parent),
      m_path(qEnvironmentVariable("ESPRESSO_WEATHER_FILE",
                                  QStringLiteral("/var/cache/espresso-clock/weather.json")))
{
    m_timer.setInterval(kReloadMs);
    connect(&m_timer, &QTimer::timeout, this, &Weather::reload);
    m_timer.start();
    reload();
}

void Weather::reload()
{
    QFile file(m_path);
    if (!file.open(QIODevice::ReadOnly))
        return; // keep whatever we had
    const QByteArray raw = file.readAll();
    if (raw == m_raw)
        return; // nothing new: no signal, no redraw
    const Snapshot next = parse(raw);
    if (!next.valid)
        return;
    m_raw = raw;
    m_snapshot = next;
    emit changed();
}

Weather::Snapshot Weather::parse(const QByteArray &json)
{
    Snapshot s;
    const QJsonObject root = QJsonDocument::fromJson(json).object();
    const QJsonObject current = root.value(QStringLiteral("current")).toObject();
    const QJsonObject daily = root.value(QStringLiteral("daily")).toObject();
    if (current.isEmpty() || daily.isEmpty())
        return s;

    // Open-Meteo returns local times without an offset ("2026-12-18T19:45")
    // when a timezone is requested.
    s.time = QDateTime::fromString(current.value(QStringLiteral("time")).toString(), Qt::ISODate);
    s.temperature = current.value(QStringLiteral("temperature_2m")).toDouble();
    s.feelsLike = current.value(QStringLiteral("apparent_temperature")).toDouble(s.temperature);
    s.code = current.value(QStringLiteral("weather_code")).toInt(-1);
    s.isDay = current.value(QStringLiteral("is_day")).toInt(1) != 0;

    const QJsonArray dates = daily.value(QStringLiteral("time")).toArray();
    const QJsonArray codes = daily.value(QStringLiteral("weather_code")).toArray();
    const QJsonArray highs = daily.value(QStringLiteral("temperature_2m_max")).toArray();
    const QJsonArray lows = daily.value(QStringLiteral("temperature_2m_min")).toArray();
    const qsizetype n = qMin(qMin(dates.size(), codes.size()), qMin(highs.size(), lows.size()));
    for (qsizetype i = 0; i < n; ++i) {
        Day day;
        day.date = QDate::fromString(dates.at(i).toString(), Qt::ISODate);
        day.code = codes.at(i).toInt(-1);
        day.high = highs.at(i).toDouble();
        day.low = lows.at(i).toDouble();
        if (day.date.isValid())
            s.days.append(day);
    }
    s.valid = s.time.isValid() && s.code >= 0 && !s.days.isEmpty();
    return s;
}

Weather::Condition Weather::describe(int code, bool isDay)
{
    // WMO weather interpretation codes, as used by Open-Meteo.
    const QString clearIcon = isDay ? QStringLiteral("sun") : QStringLiteral("moon");
    const QString partlyIcon = isDay ? QStringLiteral("weather") : QStringLiteral("moon");
    switch (code) {
    case 0: return {QStringLiteral("Despejado"), clearIcon};
    case 1: return {QStringLiteral("Mayormente despejado"), partlyIcon};
    case 2: return {QStringLiteral("Parcialmente nublado"), partlyIcon};
    case 3: return {QStringLiteral("Nublado"), QStringLiteral("cloud")};
    case 45: case 48: return {QStringLiteral("Niebla"), QStringLiteral("fog")};
    case 51: case 53: case 55: return {QStringLiteral("Llovizna"), QStringLiteral("rain")};
    case 56: case 57: return {QStringLiteral("Llovizna helada"), QStringLiteral("rain")};
    case 61: return {QStringLiteral("Lluvia débil"), QStringLiteral("rain")};
    case 63: return {QStringLiteral("Lluvia"), QStringLiteral("rain")};
    case 65: return {QStringLiteral("Lluvia fuerte"), QStringLiteral("rain")};
    case 66: case 67: return {QStringLiteral("Lluvia helada"), QStringLiteral("rain")};
    case 71: case 73: case 75: case 77: return {QStringLiteral("Nieve"), QStringLiteral("snow")};
    case 80: case 81: case 82: return {QStringLiteral("Chaparrones"), QStringLiteral("rain")};
    case 85: case 86: return {QStringLiteral("Nevadas"), QStringLiteral("snow")};
    case 95: return {QStringLiteral("Tormenta"), QStringLiteral("storm")};
    case 96: case 99: return {QStringLiteral("Tormenta con granizo"), QStringLiteral("storm")};
    default: return {QStringLiteral("Sin datos"), QStringLiteral("cloud")};
    }
}

QString Weather::dayLabel(const QDate &date, const QDate &today)
{
    if (date == today)
        return QStringLiteral("Hoy");
    // QDate::dayOfWeek(): 1 = Monday ... 7 = Sunday.
    static const char *const kNames[] = {"Lun", "Mar", "Mié", "Jue", "Vie", "Sáb", "Dom"};
    return QString::fromUtf8(kNames[date.dayOfWeek() - 1]);
}

int Weather::todayIndex() const
{
    const QDate today = QDate::currentDate();
    for (qsizetype i = 0; i < m_snapshot.days.size(); ++i)
        if (m_snapshot.days.at(i).date >= today)
            return int(i);
    return 0; // stale file: show what we have
}

QString Weather::condition() const
{
    return describe(m_snapshot.code, m_snapshot.isDay).label;
}

QString Weather::icon() const
{
    return describe(m_snapshot.code, m_snapshot.isDay).icon;
}

int Weather::high() const
{
    return m_snapshot.valid ? qRound(m_snapshot.days.at(todayIndex()).high) : 0;
}

int Weather::low() const
{
    return m_snapshot.valid ? qRound(m_snapshot.days.at(todayIndex()).low) : 0;
}

QVariantList Weather::forecast() const
{
    QVariantList list;
    const QDate today = QDate::currentDate();
    const int first = todayIndex();
    for (int i = first; i < m_snapshot.days.size() && list.size() < kForecastDays; ++i) {
        const Day &day = m_snapshot.days.at(i);
        list.append(QVariantMap{
            {QStringLiteral("label"), dayLabel(day.date, today)},
            {QStringLiteral("icon"), describe(day.code, true).icon},
            {QStringLiteral("high"), qRound(day.high)},
            {QStringLiteral("low"), qRound(day.low)},
        });
    }
    return list;
}
