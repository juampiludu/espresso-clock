// SPDX-License-Identifier: MIT
#pragma once

#include <QDateTime>
#include <QObject>
#include <QString>
#include <QTimeZone>
#include <QTimer>
#include <QtQml/qqmlregistration.h>

// The time and date as QML sees them.
//
// It wakes up exactly once per minute, at the minute boundary, so the clock
// text changes on time and nothing redraws in between (Qt Quick only renders
// when a property changes).
class Clock : public QObject
{
    Q_OBJECT
    QML_ELEMENT
    QML_SINGLETON
    Q_PROPERTY(QDateTime now READ now NOTIFY minuteChanged)
    Q_PROPERTY(QString time READ time NOTIFY timeChanged)
    Q_PROPERTY(QString date READ date NOTIFY minuteChanged)
    // The format of `time`; Main binds it to Preferences.hour24.
    Q_PROPERTY(bool hour24 READ hour24 WRITE setHour24 NOTIFY timeChanged)
    Q_PROPERTY(QString zone READ zone CONSTANT) // "Argentina (GMT−3)"
    // Does the system set the clock from the internet? "Activadas",
    // "Desactivadas", or empty until checkAutomatic() has an answer.
    Q_PROPERTY(QString automaticLabel READ automaticLabel NOTIFY automaticChanged)

public:
    explicit Clock(QObject *parent = nullptr);

    QDateTime now() const { return m_now; }
    QString time() const;  // "21:07", or "9:07"
    bool hour24() const { return m_hour24; }
    void setHour24(bool hour24);
    QString zone() const;
    QString automaticLabel() const { return m_automatic; }

    // Other times, for QML: "21:07" or "9:07 p. m."; with the article,
    // "las 21:07". The format is an argument (pass Clock.hour24), so a
    // binding follows it when it changes.
    Q_INVOKABLE static QString label(const QDateTime &when, bool hour24);
    Q_INVOKABLE static QString labelWithArticle(const QDateTime &when, bool hour24);
    // Asks systemd-timedated; the answer arrives in automaticLabel.
    Q_INVOKABLE void checkAutomatic();
    QString date() const;  // "Viernes, 18 de diciembre"

    // Pure helpers, unit tested.
    static int msUntilNextMinute(const QTime &time);
    static QString formatDate(const QDate &date);
    static QString formatZone(const QTimeZone &zone, const QDateTime &at);

signals:
    void minuteChanged();
    void timeChanged();
    void automaticChanged();

private:
    void tick();

    QDateTime m_now;
    bool m_hour24 = true;
    QString m_automatic;
    QTimer m_timer;
};
