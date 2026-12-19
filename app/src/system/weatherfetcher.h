// SPDX-License-Identifier: MIT
#pragma once

#include "openmeteo.h"

#include <QDateTime>
#include <QNetworkAccessManager>
#include <QObject>
#include <QPointer>
#include <QTimer>
#include <QUrl>

class QNetworkReply;

// Keeps the weather cache fresh: asks Open-Meteo every 30 minutes and saves
// each good answer to disk.
//
// - One request at a time, with a 20 s timeout.
// - A failure (no WiFi, DNS, TLS, HTTP error, bad JSON) retries with
//   exponential backoff: 1, 2, 4, 8, 16 minutes, then every 30. The tablet
//   never hammers the network while it is offline.
// - When the network comes back (setOnline), a pending retry runs at once.
// - The cache is written with QSaveFile: a temporary file renamed over the
//   old one, so a power cut never leaves half a JSON behind. Its mtime is
//   the time of the fetch.
class WeatherFetcher : public QObject
{
    Q_OBJECT

public:
    struct Config {
        QUrl endpoint;      // https://api.open-meteo.com/v1/forecast
        double latitude = 0;
        double longitude = 0;
        QString cachePath;  // empty: do not save
        int refreshMs = 30 * 60 * 1000;
    };

    explicit WeatherFetcher(const Config &config, QObject *parent = nullptr);

    // Schedules the first fetch: now, or when data fetched at 'lastFetch'
    // turns refreshMs old.
    void start(const QDateTime &lastFetch);
    void fetchNow();
    void setOnline(bool online);

    int failures() const { return m_failures; }
    bool busy() const { return !m_reply.isNull(); }
    int msUntilNext() const { return m_timer.isActive() ? m_timer.remainingTime() : -1; }

    // Pure helper, unit tested: the wait after 'failures' failures in a row.
    static int retryDelayMs(int failures, int refreshMs);

signals:
    void fetched(const OpenMeteo::Forecast &forecast, const QDateTime &at);
    void failed(const QString &reason);

private:
    void onFinished(QNetworkReply *reply);
    void fail(const QString &reason);
    void save(const QByteArray &json) const;

    Config m_config;
    QNetworkAccessManager m_network;
    QPointer<QNetworkReply> m_reply;
    QTimer m_timer;
    int m_failures = 0;
    bool m_online = true;
};
