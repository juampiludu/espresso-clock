// SPDX-License-Identifier: MIT
#include "weatherfetcher.h"

#include <QDebug>
#include <QDir>
#include <QFileInfo>
#include <QNetworkReply>
#include <QNetworkRequest>
#include <QSaveFile>

namespace {
constexpr int kTimeoutMs = 20 * 1000;
constexpr int kFirstRetryMs = 60 * 1000;
} // namespace

WeatherFetcher::WeatherFetcher(const Config &config, QObject *parent)
    : QObject(parent), m_config(config)
{
    m_timer.setSingleShot(true);
    connect(&m_timer, &QTimer::timeout, this, &WeatherFetcher::fetchNow);
}

void WeatherFetcher::start(const QDateTime &lastFetch)
{
    qint64 wait = 0;
    if (lastFetch.isValid()) {
        const qint64 age = lastFetch.msecsTo(QDateTime::currentDateTime());
        // A clock that jumped backwards gives a negative age: fetch now.
        if (age >= 0)
            wait = qMax<qint64>(0, m_config.refreshMs - age);
    }
    m_timer.start(int(wait));
}

void WeatherFetcher::fetchNow()
{
    if (busy())
        return;
    m_timer.stop();
    QNetworkRequest request(
        OpenMeteo::requestUrl(m_config.endpoint, m_config.latitude, m_config.longitude));
    request.setTransferTimeout(kTimeoutMs);
    request.setHeader(QNetworkRequest::UserAgentHeader, QStringLiteral("espresso-clock"));
    m_reply = m_network.get(request);
    QNetworkReply *reply = m_reply;
    connect(reply, &QNetworkReply::finished, this, [this, reply] { onFinished(reply); });
}

void WeatherFetcher::setOnline(bool online)
{
    const bool cameBack = online && !m_online;
    m_online = online;
    if (cameBack && m_failures > 0)
        fetchNow();
}

int WeatherFetcher::retryDelayMs(int failures, int refreshMs)
{
    if (failures <= 0)
        return refreshMs;
    // 1, 2, 4, 8, 16 minutes, ... capped at the refresh interval.
    const qint64 delay = qint64(kFirstRetryMs) << qMin(failures - 1, 20);
    return int(qMin<qint64>(delay, refreshMs));
}

void WeatherFetcher::onFinished(QNetworkReply *reply)
{
    // deleteLater() only deletes on the next event loop pass: clear the
    // pointer now, or busy() would refuse a fetch until then.
    reply->deleteLater();
    m_reply.clear();
    if (reply->error() != QNetworkReply::NoError) {
        fail(reply->errorString());
        return;
    }
    const QByteArray json = reply->readAll();
    const OpenMeteo::Forecast forecast = OpenMeteo::parse(json);
    if (!forecast.valid) {
        fail(QStringLiteral("unexpected response (%1 bytes)").arg(json.size()));
        return;
    }
    save(json);
    m_failures = 0;
    m_timer.start(m_config.refreshMs);
    emit fetched(forecast, QDateTime::currentDateTime());
}

void WeatherFetcher::fail(const QString &reason)
{
    ++m_failures;
    const int delay = retryDelayMs(m_failures, m_config.refreshMs);
    qWarning().noquote() << "weather: fetch failed:" << reason << "- retry in" << delay / 1000
                         << "s";
    m_timer.start(delay);
    emit failed(reason);
}

void WeatherFetcher::save(const QByteArray &json) const
{
    if (m_config.cachePath.isEmpty())
        return;
    QDir().mkpath(QFileInfo(m_config.cachePath).path());
    QSaveFile file(m_config.cachePath);
    if (!file.open(QIODevice::WriteOnly) || file.write(json) != json.size() || !file.commit())
        qWarning().noquote() << "weather: cannot save" << m_config.cachePath << file.errorString();
}
