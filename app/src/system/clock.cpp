// SPDX-License-Identifier: MIT
#include "clock.h"

#include <QLocale>

namespace {
// Fire slightly after the boundary, so currentDateTime() is past it.
constexpr int kTickSlackMs = 20;
}

Clock::Clock(QObject *parent) : QObject(parent)
{
    m_timer.setSingleShot(true);
    m_timer.setTimerType(Qt::PreciseTimer);
    connect(&m_timer, &QTimer::timeout, this, &Clock::tick);
    tick();
}

void Clock::tick()
{
    m_now = QDateTime::currentDateTime();
    emit minuteChanged();
    // Re-aim at the next boundary every time: no drift, and it recovers on its
    // own when NTP or the user changes the clock.
    m_timer.start(msUntilNextMinute(m_now.time()) + kTickSlackMs);
}

QString Clock::time() const
{
    return m_now.toString(QStringLiteral("HH:mm"));
}

QString Clock::date() const
{
    return formatDate(m_now.date());
}

int Clock::msUntilNextMinute(const QTime &time)
{
    return 60000 - (time.second() * 1000 + time.msec());
}

QString Clock::formatDate(const QDate &date)
{
    // The UI language is Spanish (Argentina): "viernes, 18 de diciembre".
    const QLocale locale(QLocale::Spanish, QLocale::Argentina);
    QString text = locale.toString(date, QStringLiteral("dddd, d 'de' MMMM"));
    if (!text.isEmpty())
        text[0] = text[0].toUpper();
    return text;
}
