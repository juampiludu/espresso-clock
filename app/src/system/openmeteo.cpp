// SPDX-License-Identifier: MIT
#include "openmeteo.h"

#include <QJsonArray>
#include <QJsonDocument>
#include <QJsonObject>
#include <QTimeZone>
#include <QUrlQuery>

namespace OpenMeteo {

namespace {

constexpr qint64 kHourSecs = 3600;

// The variables shared by "current" and "hourly" (see Conditions).
constexpr const char *kConditionFields =
    "temperature_2m,apparent_temperature,weather_code,is_day,relative_humidity_2m,"
    "dew_point_2m,wind_speed_10m,wind_direction_10m,pressure_msl";

// Open-Meteo sends local wall times ("2026-12-19T12:00"); pin them to the
// place's offset so they compare correctly with QDateTime::currentDateTime().
QDateTime localTime(const QJsonValue &value, const QTimeZone &zone)
{
    const QDateTime wall = QDateTime::fromString(value.toString(), Qt::ISODate);
    return wall.isValid() ? QDateTime(wall.date(), wall.time(), zone) : QDateTime();
}

// One column of a "hourly" or "daily" block, read with a default when the
// column is missing or shorter than the time column.
struct Column {
    QJsonArray values;
    double number(qsizetype i, double fallback = 0) const
    {
        return i < values.size() ? values.at(i).toDouble(fallback) : fallback;
    }
};

Column column(const QJsonObject &block, const char *name)
{
    return {block.value(QLatin1StringView(name)).toArray()};
}

Conditions readCurrent(const QJsonObject &c, const QTimeZone &zone)
{
    Conditions out;
    out.time = localTime(c.value(QStringLiteral("time")), zone);
    out.temperature = c.value(QStringLiteral("temperature_2m")).toDouble();
    out.feelsLike = c.value(QStringLiteral("apparent_temperature")).toDouble(out.temperature);
    out.code = c.value(QStringLiteral("weather_code")).toInt(-1);
    out.isDay = c.value(QStringLiteral("is_day")).toInt(1) != 0;
    out.humidity = c.value(QStringLiteral("relative_humidity_2m")).toDouble();
    out.dewPoint = c.value(QStringLiteral("dew_point_2m")).toDouble();
    out.windSpeed = c.value(QStringLiteral("wind_speed_10m")).toDouble();
    out.windDirection = c.value(QStringLiteral("wind_direction_10m")).toDouble();
    out.pressure = c.value(QStringLiteral("pressure_msl")).toDouble();
    return out;
}

QList<Hour> readHours(const QJsonObject &h, const QTimeZone &zone)
{
    const QJsonArray times = h.value(QStringLiteral("time")).toArray();
    const Column temperature = column(h, "temperature_2m");
    const Column feelsLike = column(h, "apparent_temperature");
    const Column code = column(h, "weather_code");
    const Column isDay = column(h, "is_day");
    const Column humidity = column(h, "relative_humidity_2m");
    const Column dewPoint = column(h, "dew_point_2m");
    const Column windSpeed = column(h, "wind_speed_10m");
    const Column windDirection = column(h, "wind_direction_10m");
    const Column pressure = column(h, "pressure_msl");
    const Column rainChance = column(h, "precipitation_probability");
    const Column rain = column(h, "precipitation");

    QList<Hour> hours;
    hours.reserve(times.size());
    for (qsizetype i = 0; i < times.size(); ++i) {
        Hour hour;
        hour.time = localTime(times.at(i), zone);
        if (!hour.time.isValid())
            continue;
        hour.temperature = temperature.number(i);
        hour.feelsLike = feelsLike.number(i, hour.temperature);
        hour.code = int(code.number(i, -1));
        hour.isDay = isDay.number(i, 1) != 0;
        hour.humidity = humidity.number(i);
        hour.dewPoint = dewPoint.number(i);
        hour.windSpeed = windSpeed.number(i);
        hour.windDirection = windDirection.number(i);
        hour.pressure = pressure.number(i);
        hour.rainChance = int(rainChance.number(i));
        hour.rain = rain.number(i);
        hours.append(hour);
    }
    return hours;
}

QList<Day> readDays(const QJsonObject &d, const QTimeZone &zone)
{
    const QJsonArray dates = d.value(QStringLiteral("time")).toArray();
    const Column code = column(d, "weather_code");
    const Column high = column(d, "temperature_2m_max");
    const Column low = column(d, "temperature_2m_min");
    const Column rainChance = column(d, "precipitation_probability_max");
    const Column uv = column(d, "uv_index_max");
    const QJsonArray sunrise = d.value(QStringLiteral("sunrise")).toArray();
    const QJsonArray sunset = d.value(QStringLiteral("sunset")).toArray();

    QList<Day> days;
    days.reserve(dates.size());
    for (qsizetype i = 0; i < dates.size(); ++i) {
        Day day;
        day.date = QDate::fromString(dates.at(i).toString(), Qt::ISODate);
        if (!day.date.isValid())
            continue;
        day.code = int(code.number(i, -1));
        day.high = high.number(i);
        day.low = low.number(i);
        day.rainChance = int(rainChance.number(i));
        day.uvMax = uv.number(i);
        day.sunrise = localTime(sunrise.at(i), zone);
        day.sunset = localTime(sunset.at(i), zone);
        days.append(day);
    }
    return days;
}

// The hourly slot that contains 't' (its start is at most an hour before).
qsizetype slotAt(const Forecast &f, const QDateTime &t)
{
    for (qsizetype i = f.hours.size() - 1; i >= 0; --i) {
        const qint64 since = f.hours.at(i).time.secsTo(t);
        if (since >= 0)
            return since < kHourSecs ? i : -1;
    }
    return -1;
}

} // namespace

QUrl requestUrl(const QUrl &endpoint, double latitude, double longitude)
{
    QUrlQuery query;
    query.addQueryItem(QStringLiteral("latitude"), QString::number(latitude, 'f', 4));
    query.addQueryItem(QStringLiteral("longitude"), QString::number(longitude, 'f', 4));
    query.addQueryItem(QStringLiteral("timezone"), QStringLiteral("auto"));
    query.addQueryItem(QStringLiteral("current"), QLatin1StringView(kConditionFields));
    query.addQueryItem(QStringLiteral("hourly"),
                       QLatin1StringView(kConditionFields)
                           + QStringLiteral(",precipitation_probability,precipitation"));
    // Without forecast_hours, past_hours stretches the hourly block to 16 days.
    query.addQueryItem(QStringLiteral("past_hours"), QStringLiteral("3"));
    query.addQueryItem(QStringLiteral("forecast_hours"), QStringLiteral("168"));
    query.addQueryItem(QStringLiteral("daily"),
                       QStringLiteral("weather_code,temperature_2m_max,temperature_2m_min,"
                                      "precipitation_probability_max,uv_index_max,sunrise,sunset"));
    query.addQueryItem(QStringLiteral("forecast_days"), QStringLiteral("7"));
    QUrl url = endpoint;
    url.setQuery(query);
    return url;
}

Forecast parse(const QByteArray &json)
{
    Forecast f;
    const QJsonObject root = QJsonDocument::fromJson(json).object();
    const QJsonObject current = root.value(QStringLiteral("current")).toObject();
    const QJsonObject daily = root.value(QStringLiteral("daily")).toObject();
    if (current.isEmpty() || daily.isEmpty())
        return f;

    f.utcOffset = root.value(QStringLiteral("utc_offset_seconds")).toInt();
    const QTimeZone zone = QTimeZone::fromSecondsAheadOfUtc(f.utcOffset);
    f.latitude = root.value(QStringLiteral("latitude")).toDouble();
    f.longitude = root.value(QStringLiteral("longitude")).toDouble();
    f.current = readCurrent(current, zone);
    f.hours = readHours(root.value(QStringLiteral("hourly")).toObject(), zone);
    f.days = readDays(daily, zone);
    f.valid = f.current.time.isValid() && f.current.code >= 0 && !f.days.isEmpty();
    return f;
}

Conditions conditionsAt(const Forecast &f, const QDateTime &now)
{
    if (qAbs(f.current.time.secsTo(now)) < kHourSecs)
        return f.current;
    const qsizetype i = slotAt(f, now);
    return i >= 0 ? Conditions(f.hours.at(i)) : f.current;
}

bool covers(const Forecast &f, const QDateTime &now)
{
    if (!f.valid)
        return false;
    if (!f.hours.isEmpty())
        return now < f.hours.last().time.addSecs(kHourSecs);
    return localDate(f, now) <= f.days.last().date;
}

QList<Hour> hoursAfter(const Forecast &f, const QDateTime &now, int count)
{
    QList<Hour> out;
    for (const Hour &hour : f.hours) {
        if (out.size() >= count)
            break;
        if (hour.time > now)
            out.append(hour);
    }
    return out;
}

double rainNext24h(const Forecast &f, const QDateTime &now)
{
    const QDateTime end = now.addSecs(24 * kHourSecs);
    double total = 0;
    for (const Hour &hour : f.hours)
        if (hour.time > now && hour.time <= end)
            total += hour.rain;
    return total;
}

std::optional<double> pressureChange3h(const Forecast &f, const QDateTime &now)
{
    const qsizetype then = slotAt(f, now.addSecs(-3 * kHourSecs));
    if (then < 0)
        return std::nullopt;
    return conditionsAt(f, now).pressure - f.hours.at(then).pressure;
}

int dayIndex(const Forecast &f, const QDate &today)
{
    for (qsizetype i = 0; i < f.days.size(); ++i)
        if (f.days.at(i).date >= today)
            return int(i);
    return -1;
}

QDate localDate(const Forecast &f, const QDateTime &now)
{
    return now.toOffsetFromUtc(f.utcOffset).date();
}

} // namespace OpenMeteo
