// SPDX-License-Identifier: MIT
#pragma once

#include <QByteArray>
#include <QDate>
#include <QDateTime>
#include <QList>
#include <QUrl>
#include <optional>

// The Open-Meteo forecast API (https://open-meteo.com/en/docs): what we ask
// for, how we read the answer, and which part of it applies at a given moment.
//
// Everything here is pure (no network, no files, no clock), so it is unit
// tested against a real response saved in app/dev.
namespace OpenMeteo {

// The weather at one moment: the "current" block, or one hourly slot.
struct Conditions {
    QDateTime time;           // carries the location's UTC offset
    double temperature = 0;   // °C
    double feelsLike = 0;     // °C
    int code = -1;            // WMO weather interpretation code
    bool isDay = true;
    double humidity = 0;      // %
    double dewPoint = 0;      // °C
    double windSpeed = 0;     // km/h
    double windDirection = 0; // degrees the wind blows from (0 = north)
    double pressure = 0;      // hPa, reduced to sea level
};

struct Hour : Conditions {
    int rainChance = 0; // %
    double rain = 0;    // mm fallen in the hour that ends at 'time'
};

struct Day {
    QDate date;
    int code = -1;
    double high = 0;
    double low = 0;
    int rainChance = 0; // %, the day's maximum
    double uvMax = 0;
    QDateTime sunrise;
    QDateTime sunset;
};

struct Forecast {
    bool valid = false;
    double latitude = 0; // the model's grid point, near the one we asked for
    double longitude = 0;
    int utcOffset = 0; // seconds, the place's offset when it was fetched
    Conditions current;
    QList<Hour> hours; // a few past hours, then 7 days ahead
    QList<Day> days;
};

// The request for one place: current conditions, 3 past hours (for the
// pressure trend) plus 7 days hourly, and 7 days daily, in the place's own
// time zone.
QUrl requestUrl(const QUrl &endpoint, double latitude, double longitude);

// Parses a /v1/forecast response (the format requestUrl asks for). Times
// come without an offset; utc_offset_seconds turns them into real instants.
Forecast parse(const QByteArray &json);

// The conditions to show at 'now': the current block while it is under an
// hour old, else the hourly slot that contains 'now' (offline, the cache keeps
// working for days).
Conditions conditionsAt(const Forecast &forecast, const QDateTime &now);

// Whether the forecast still covers 'now' (it ends 7 days after the fetch).
bool covers(const Forecast &forecast, const QDateTime &now);

// Up to 'count' hourly slots that start after 'now'.
QList<Hour> hoursAfter(const Forecast &forecast, const QDateTime &now, int count);

// Rain expected in the 24 hours after 'now', in mm.
double rainNext24h(const Forecast &forecast, const QDateTime &now);

// Pressure at 'now' minus the pressure three hours earlier, in hPa.
std::optional<double> pressureChange3h(const Forecast &forecast, const QDateTime &now);

// Index of 'today' in days, or of the first later day; -1 if all are past.
int dayIndex(const Forecast &forecast, const QDate &today);

// The location's calendar date at 'now'.
QDate localDate(const Forecast &forecast, const QDateTime &now);

} // namespace OpenMeteo
