// SPDX-License-Identifier: MIT
#pragma once

#include <QDate>
#include <QDateTime>
#include <QList>
#include <QObject>
#include <QString>
#include <QTimer>
#include <QVariantList>
#include <QtQml/qqmlregistration.h>

// Current weather and a short forecast, for the clock page and the weather
// page.
//
// Stage 4.3 reads a cached Open-Meteo response from disk (ESPRESSO_WEATHER_FILE,
// default /var/cache/espresso-clock/weather.json). Stage 4.5 adds the HTTP
// fetch that keeps that file fresh. The parsing and the WMO code mapping are
// pure functions, unit tested against a real response (app/dev).
class Weather : public QObject
{
    Q_OBJECT
    QML_ELEMENT
    QML_SINGLETON
    Q_PROPERTY(bool available READ available NOTIFY changed)
    Q_PROPERTY(int temperature READ temperature NOTIFY changed)
    Q_PROPERTY(int feelsLike READ feelsLike NOTIFY changed)
    Q_PROPERTY(QString condition READ condition NOTIFY changed)
    Q_PROPERTY(QString icon READ icon NOTIFY changed)
    Q_PROPERTY(int high READ high NOTIFY changed)
    Q_PROPERTY(int low READ low NOTIFY changed)
    // Up to 5 days starting today: [{label, icon, high, low}, ...]
    Q_PROPERTY(QVariantList forecast READ forecast NOTIFY changed)
    Q_PROPERTY(QDateTime updated READ updated NOTIFY changed)

public:
    struct Day {
        QDate date;
        int code = -1;
        double high = 0;
        double low = 0;
    };
    struct Snapshot {
        bool valid = false;
        QDateTime time; // local time of the "current" block
        double temperature = 0;
        double feelsLike = 0;
        int code = -1;
        bool isDay = true;
        QList<Day> days;
    };
    struct Condition {
        QString label; // Spanish, for the UI
        QString icon;  // name in EspressoClock.Ui's icon set
    };

    explicit Weather(QObject *parent = nullptr);

    bool available() const { return m_snapshot.valid; }
    int temperature() const { return qRound(m_snapshot.temperature); }
    int feelsLike() const { return qRound(m_snapshot.feelsLike); }
    QString condition() const;
    QString icon() const;
    int high() const;
    int low() const;
    QVariantList forecast() const;
    QDateTime updated() const { return m_snapshot.time; }

    // Pure helpers, unit tested.
    // Reads the weather file again ("Actualizar clima"). Stage 4.5 turns this
    // into a fetch from Open-Meteo.
    Q_INVOKABLE void reload();

    static Snapshot parse(const QByteArray &json); // Open-Meteo /v1/forecast
    static Condition describe(int wmoCode, bool isDay);
    static QString dayLabel(const QDate &date, const QDate &today);

signals:
    void changed();

private:
    int todayIndex() const; // first forecast day that is not in the past

    QString m_path;
    QByteArray m_raw;
    Snapshot m_snapshot;
    QTimer m_timer;
};
