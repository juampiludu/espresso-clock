// SPDX-License-Identifier: MIT
#pragma once

#include "openmeteo.h"

#include <QDate>
#include <QDateTime>
#include <QObject>
#include <QString>
#include <QTimer>
#include <QVariantList>
#include <QVariantMap>
#include <QtQml/qqmlregistration.h>
#include <optional>

class WeatherFetcher;

// The weather as the UI shows it: the clock page's widget and the Clima tab.
//
// Data flow: WeatherFetcher asks Open-Meteo every 30 minutes and saves the
// answer to a disk cache (/var/cache/espresso-clock/weather.json); at start
// the cache is read, so the weather shows at once, network or not. The cache
// holds 7 days hourly: offline, "now" comes from the matching hourly slot and
// past hours and days drop off, so the screen stays right for days.
//
// Every property comes from buildView(), a pure function of the forecast, the
// fetch time and the current time. A one-minute timer re-evaluates it and
// emits changed() only when the result differs, so nothing redraws for
// nothing.
//
// Configuration (environment, /etc/espresso-clock/env on the tablet):
//   ESPRESSO_WEATHER_PLACE, _LAT, _LON  the place (default Mendiolaza)
//   ESPRESSO_WEATHER_FILE   the cache file
//   ESPRESSO_WEATHER_URL    the API endpoint; "off" reads the cache only
//                           (tests, screenshots)
//   ESPRESSO_FIXED_TIME     freezes "now" (screenshots), as in Clock
class Weather : public QObject
{
    Q_OBJECT
    QML_ELEMENT
    QML_SINGLETON
    Q_PROPERTY(QString place READ place CONSTANT)
    Q_PROPERTY(QString region READ region CONSTANT) // "Córdoba, Argentina"; may be empty
    // The format of the hours; Main binds it to Preferences.hour24.
    Q_PROPERTY(bool hour24 READ hour24 WRITE setHour24 NOTIFY hour24Changed)
    Q_PROPERTY(bool online READ online WRITE setOnline NOTIFY onlineChanged)
    Q_PROPERTY(bool available READ available NOTIFY changed)
    Q_PROPERTY(int temperature READ temperature NOTIFY changed)
    Q_PROPERTY(int feelsLike READ feelsLike NOTIFY changed)
    Q_PROPERTY(QString condition READ condition NOTIFY changed)
    Q_PROPERTY(QString icon READ icon NOTIFY changed)
    Q_PROPERTY(int high READ high NOTIFY changed)
    Q_PROPERTY(int low READ low NOTIFY changed)
    // Up to 6 days from today: [{label, icon, high, low, rainChance}, ...]
    Q_PROPERTY(QVariantList forecast READ forecast NOTIFY changed)
    // The next 12 hours: [{label, icon, temperature, rainChance}, ...]
    Q_PROPERTY(QVariantList hourly READ hourly NOTIFY changed)
    Q_PROPERTY(int humidity READ humidity NOTIFY changed)        // %
    Q_PROPERTY(int dewPoint READ dewPoint NOTIFY changed)        // °C
    Q_PROPERTY(int windSpeed READ windSpeed NOTIFY changed)      // km/h
    Q_PROPERTY(QString windFrom READ windFrom NOTIFY changed)    // "Del noreste"
    Q_PROPERTY(int uvIndex READ uvIndex NOTIFY changed)          // today's maximum
    Q_PROPERTY(QString uvLabel READ uvLabel NOTIFY changed)      // "Muy alto"
    Q_PROPERTY(QString sunrise READ sunrise NOTIFY changed)      // "06:08"
    Q_PROPERTY(QString sunset READ sunset NOTIFY changed)
    Q_PROPERTY(QString rain READ rain NOTIFY changed)            // next 24 h, "3,6 mm"
    Q_PROPERTY(int pressure READ pressure NOTIFY changed)        // hPa
    Q_PROPERTY(QString pressureTrend READ pressureTrend NOTIFY changed)
    Q_PROPERTY(QDateTime updated READ updated NOTIFY changed)    // last good fetch
    // More than an hour since the last good fetch; age says how long.
    Q_PROPERTY(bool stale READ stale NOTIFY changed)
    Q_PROPERTY(QString age READ age NOTIFY changed)              // "hace 3 h"
    // What the UI says when stale: "Sin conexión · hace 3 h" without WiFi,
    // "Sin actualizar · hace 3 h" when WiFi is up but Open-Meteo fails.
    Q_PROPERTY(QString staleLabel READ staleLabel NOTIFY changed)

public:
    struct Condition {
        QString label; // Spanish, for the UI
        QString icon;  // name in EspressoClock.Ui's icon set
    };

    explicit Weather(QObject *parent = nullptr);
    ~Weather() override;

    QString place() const { return m_place; }
    QString region() const;
    bool hour24() const { return m_hour24; }
    void setHour24(bool hour24);
    bool online() const { return m_online; }
    void setOnline(bool online);

    bool available() const { return value("available").toBool(); }
    int temperature() const { return value("temperature").toInt(); }
    int feelsLike() const { return value("feelsLike").toInt(); }
    QString condition() const { return value("condition").toString(); }
    QString icon() const { return m_view.value(QStringLiteral("icon"), QStringLiteral("cloud")).toString(); }
    int high() const { return value("high").toInt(); }
    int low() const { return value("low").toInt(); }
    QVariantList forecast() const { return value("forecast").toList(); }
    QVariantList hourly() const { return value("hourly").toList(); }
    int humidity() const { return value("humidity").toInt(); }
    int dewPoint() const { return value("dewPoint").toInt(); }
    int windSpeed() const { return value("windSpeed").toInt(); }
    QString windFrom() const { return value("windFrom").toString(); }
    int uvIndex() const { return value("uvIndex").toInt(); }
    QString uvLabel() const { return value("uvLabel").toString(); }
    QString sunrise() const { return value("sunrise").toString(); }
    QString sunset() const { return value("sunset").toString(); }
    QString rain() const { return value("rain").toString(); }
    int pressure() const { return value("pressure").toInt(); }
    QString pressureTrend() const { return value("pressureTrend").toString(); }
    QDateTime updated() const { return value("updated").toDateTime(); }
    bool stale() const { return value("stale").toBool(); }
    QString age() const { return value("age").toString(); }
    QString staleLabel() const { return staleLabel(m_online, age()); }

    // "Actualizar clima": fetch now (or re-read the cache when fetching is off).
    Q_INVOKABLE void refresh();

    Q_INVOKABLE static QString ageLabel(qint64 seconds); // "hace 5 min"

    // Pure helpers, unit tested.
    static QVariantMap buildView(const OpenMeteo::Forecast &forecast, const QDateTime &fetchedAt,
                                 const QDateTime &now, bool hour24 = true);
    static Condition describe(int wmoCode, bool isDay);
    static QString dayLabel(const QDate &date, const QDate &today);
    static QString windLabel(double degrees, double speed); // "Del noreste"
    static QString uvLevel(double index);                   // WHO scale
    static QString trendLabel(std::optional<double> change3h);
    static QString formatRain(double mm);
    static QString staleLabel(bool online, const QString &age);

signals:
    void changed();
    void refreshed(bool ok); // a fetch ended, asked for or not
    void onlineChanged();
    void hour24Changed();

private:
    QVariant value(const char *key) const { return m_view.value(QLatin1StringView(key)); }
    QDateTime now() const;
    void loadCache();
    void updateView();

    QString m_place;
    QString m_path;
    QDateTime m_fixedNow;
    bool m_online = true;
    bool m_hour24 = true;
    OpenMeteo::Forecast m_forecast;
    QDateTime m_fetchedAt;
    QVariantMap m_view;
    QTimer m_tick;
    WeatherFetcher *m_fetcher = nullptr;
};
