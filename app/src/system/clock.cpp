// SPDX-License-Identifier: MIT
#include "clock.h"

#include "timeformat.h"

#include <QDBusConnection>
#include <QDBusMessage>
#include <QDBusPendingCallWatcher>
#include <QDBusPendingReply>
#include <QDBusVariant>
#include <QLocale>
#include <QtGlobal>

namespace {
// Fire slightly after the boundary, so currentDateTime() is past it.
constexpr int kTickSlackMs = 20;
}

Clock::Clock(QObject *parent) : QObject(parent)
{
    // Development: ESPRESSO_FIXED_TIME=2026-12-18T23:59 freezes the clock
    // (screenshots, layout checks with the widest times).
    const QDateTime fixed = QDateTime::fromString(qEnvironmentVariable("ESPRESSO_FIXED_TIME"), Qt::ISODate);
    if (fixed.isValid()) {
        m_now = fixed;
        return;
    }
    m_timer.setSingleShot(true);
    m_timer.setTimerType(Qt::PreciseTimer);
    connect(&m_timer, &QTimer::timeout, this, &Clock::tick);
    tick();
}

void Clock::tick()
{
    m_now = QDateTime::currentDateTime();
    emit minuteChanged();
    emit timeChanged();
    // Re-aim at the next boundary every time: no drift, and it recovers on its
    // own when NTP or the user changes the clock.
    m_timer.start(msUntilNextMinute(m_now.time()) + kTickSlackMs);
}

QString Clock::time() const
{
    return TimeFormat::clock(m_now.time(), m_hour24);
}

void Clock::setHour24(bool hour24)
{
    if (hour24 == m_hour24)
        return;
    m_hour24 = hour24;
    emit timeChanged();
}

QString Clock::label(const QDateTime &when, bool hour24)
{
    return when.isValid() ? TimeFormat::label(when.toLocalTime().time(), hour24) : QString();
}

QString Clock::labelWithArticle(const QDateTime &when, bool hour24)
{
    return when.isValid() ? TimeFormat::withArticle(when.toLocalTime().time(), hour24) : QString();
}

QString Clock::zone() const
{
    return formatZone(QTimeZone::systemTimeZone(), m_now);
}

QString Clock::formatZone(const QTimeZone &zone, const QDateTime &at)
{
    // The country in Spanish; if Qt does not know it, the zone's city.
    QString name;
    for (const QLocale &locale : QLocale::matchingLocales(QLocale::Spanish, QLocale::AnyScript, zone.territory()))
        if (zone.territory() != QLocale::AnyTerritory && locale.territory() == zone.territory())
            name = locale.nativeTerritoryName();
    if (name.isEmpty())
        name = QString::fromUtf8(zone.id()).section(u'/', -1).replace(u'_', u' ');
    const int minutes = zone.offsetFromUtc(at) / 60;
    QString offset = QStringLiteral("GMT");
    if (minutes != 0)
        offset += (minutes < 0 ? QChar(0x2212) : QChar(u'+')) + QString::number(qAbs(minutes) / 60);
    if (minutes % 60 != 0)
        offset += QStringLiteral(":%1").arg(qAbs(minutes) % 60, 2, 10, QLatin1Char('0'));
    return QStringLiteral("%1 (%2)").arg(name, offset);
}

void Clock::checkAutomatic()
{
    QDBusMessage call = QDBusMessage::createMethodCall(
        QStringLiteral("org.freedesktop.timedate1"), QStringLiteral("/org/freedesktop/timedate1"),
        QStringLiteral("org.freedesktop.DBus.Properties"), QStringLiteral("Get"));
    call << QStringLiteral("org.freedesktop.timedate1") << QStringLiteral("NTP");
    auto *watcher = new QDBusPendingCallWatcher(QDBusConnection::systemBus().asyncCall(call), this);
    connect(watcher, &QDBusPendingCallWatcher::finished, this, [this, watcher] {
        watcher->deleteLater();
        const QDBusPendingReply<QDBusVariant> reply = *watcher;
        const QString answer = reply.isError() ? QString()
            : reply.value().variant().toBool() ? QStringLiteral("Activadas") : QStringLiteral("Desactivadas");
        if (answer == m_automatic)
            return;
        m_automatic = answer;
        emit automaticChanged();
    });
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
