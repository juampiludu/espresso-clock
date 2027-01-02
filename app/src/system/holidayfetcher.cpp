// SPDX-License-Identifier: MIT
#include "holidayfetcher.h"

#include "holidaycalendar.h"
#include "weatherfetcher.h"

#include <QDir>
#include <QFile>
#include <QNetworkReply>
#include <QNetworkRequest>
#include <QSaveFile>

namespace {
constexpr int kTimeoutMs = 20 * 1000;
constexpr int kLongestRetryMs = 60 * 60 * 1000;

bool save(const QString &path, const QByteArray &data)
{
    QSaveFile file(path);
    return file.open(QIODevice::WriteOnly) && file.write(data) == data.size() && file.commit();
}

QString etagPath(const QString &path)
{
    return path + QStringLiteral(".etag");
}

QByteArray savedEtag(const QString &path)
{
    QFile etag(etagPath(path));
    return QFile::exists(path) && etag.open(QIODevice::ReadOnly) ? etag.readAll() : QByteArray();
}
} // namespace

HolidayFetcher::HolidayFetcher(const QString &address, const QString &directory, QObject *parent)
    : QObject(parent), m_address(address), m_directory(directory)
{
}

QString HolidayFetcher::filePath(const QString &directory, int year)
{
    return QStringLiteral("%1/holidays-%2.json").arg(directory).arg(year);
}

QDateTime HolidayFetcher::lastCheckTime(const QDateTime &now)
{
    const QDateTime today(now.date(), QTime(kHour, 0));
    return now >= today ? today : today.addDays(-1);
}

void HolidayFetcher::tick(const QDateTime &now)
{
    m_now = now;
    if (busy() || !m_online)
        return;
    if (m_checked.isValid() && m_checked >= lastCheckTime(now) && m_checked <= now)
        return;
    // A retry too far away: the clock was set back.
    if (m_retryAt.isValid() && now < m_retryAt && now.msecsTo(m_retryAt) <= kLongestRetryMs)
        return;
    const int year = now.date().year();
    m_failed = false;
    m_pending = {year, year + 1};
    if (!QFile::exists(filePath(m_directory, year - 1)))
        m_pending.append(year - 1);
    fetchNext();
}

void HolidayFetcher::setOnline(bool online)
{
    const bool cameBack = online && !m_online;
    m_online = online;
    if (!cameBack || !m_now.isValid())
        return;
    m_retryAt = {};
    tick(m_now);
}

void HolidayFetcher::fetchNext()
{
    const int year = m_pending.constFirst();
    QNetworkRequest request(QUrl(m_address.arg(year)));
    request.setTransferTimeout(kTimeoutMs);
    request.setHeader(QNetworkRequest::UserAgentHeader, QStringLiteral("espresso-clock"));
    if (const QByteArray etag = savedEtag(filePath(m_directory, year)); !etag.isEmpty())
        request.setRawHeader("If-None-Match", etag);
    QNetworkReply *reply = m_network.get(request);
    connect(reply, &QNetworkReply::finished, this, [this, reply, year] { onFinished(reply, year); });
}

void HolidayFetcher::onFinished(QNetworkReply *reply, int year)
{
    reply->deleteLater();
    const int status = reply->attribute(QNetworkRequest::HttpStatusCodeAttribute).toInt();
    if (status == 200 && reply->error() == QNetworkReply::NoError) {
        const QByteArray json = reply->readAll();
        const QString path = filePath(m_directory, year);
        QDir().mkpath(m_directory);
        // Never over a good file with something that is not one. The ETag
        // goes last: without it, the next round only asks for everything.
        if (!HolidayCalendar::parse(json, year, QString())) {
            qWarning("holidays: unexpected answer for %d (%lld bytes)", year, qlonglong(json.size()));
            m_failed = true;
        } else if (QFile::remove(etagPath(path)); !save(path, json)) {
            qWarning("holidays: could not write %s", qPrintable(path));
            m_failed = true;
        } else {
            save(etagPath(path), reply->rawHeader("ETag"));
            emit changed(year);
        }
    } else if (status != 304 && status != 404) {
        qWarning("holidays: could not get %d: %s", year, qPrintable(reply->errorString()));
        m_failed = true;
    }

    m_pending.removeFirst();
    if (!m_pending.isEmpty()) {
        fetchNext();
        return;
    }
    if (!m_failed) {
        m_failures = 0;
        m_retryAt = {};
        m_checked = m_now;
    } else {
        m_retryAt = m_now.addMSecs(WeatherFetcher::retryDelayMs(++m_failures, kLongestRetryMs));
    }
}
