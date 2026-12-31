// SPDX-License-Identifier: MIT
#pragma once

#include <QString>
#include <QTime>

// How the UI writes a time, in the 24-hour or the 12-hour format. The one place
// that knows both (user, 2026-12-31): the current time never says a. m. or
// p. m., every other time does, except sunrise and sunset, which cannot be
// mistaken.
namespace TimeFormat {

// "21:07" or "9:07": the clock itself, sunrise and sunset.
inline QString clock(const QTime &time, bool hour24)
{
    if (hour24)
        return time.toString(QStringLiteral("HH:mm"));
    const int hour = time.hour() % 12;
    return QStringLiteral("%1:%2").arg(hour == 0 ? 12 : hour).arg(time.minute(), 2, 10, QLatin1Char('0'));
}

// "21:07" or "9:07 p. m.": any time that is not now. The spaces do not break.
inline QString label(const QTime &time, bool hour24)
{
    if (hour24)
        return clock(time, true);
    return clock(time, false) + (time.hour() < 12 ? QStringLiteral("\u00a0a.\u00a0m.") : QStringLiteral("\u00a0p.\u00a0m."));
}

// "21" or "9 pm": the columns of the hourly forecast.
inline QString hour(const QTime &time, bool hour24)
{
    if (hour24)
        return time.toString(QStringLiteral("HH"));
    const int hour = time.hour() % 12;
    return QStringLiteral("%1 %2").arg(hour == 0 ? 12 : hour)
        .arg(time.hour() < 12 ? QStringLiteral("am") : QStringLiteral("pm"));
}

// "las 21:07", "la 1:07 p. m.": after "desde".
inline QString withArticle(const QTime &time, bool hour24)
{
    const bool one = time.hour() == 1 || (!hour24 && time.hour() == 13);
    return (one ? QStringLiteral("la ") : QStringLiteral("las ")) + label(time, hour24);
}

} // namespace TimeFormat
