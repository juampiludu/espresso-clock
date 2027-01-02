// SPDX-License-Identifier: MIT
#pragma once

#include <QDateTime>
#include <QNetworkAccessManager>
#include <QObject>
#include <QPointer>

class QNetworkReply;

// Keeps the official holiday files on disk: asks for them once a day, from
// 6:00 on (user, 2026-12-31: first thing in the morning), and once after a start.
//
// - The years: this one and the next one, and the last one if it is missing
//   (its file does not change any more).
// - It sends back the ETag of what it has: unchanged files answer 304 with no
//   data. A 404 is a file that is not out yet: no error, it asks again tomorrow.
// - Any other failure is tried again after 1, 2, 4... minutes, at most every
//   hour, and at once when the network comes back.
// - It has no timer of its own: whoever owns it calls tick() every minute.
class HolidayFetcher : public QObject
{
    Q_OBJECT

public:
    static constexpr int kHour = 6;

    // `address`: with %1 for the year. `directory`: where the files are kept.
    HolidayFetcher(const QString &address, const QString &directory, QObject *parent = nullptr);

    void tick(const QDateTime &now);
    void setOnline(bool online);
    bool busy() const { return !m_pending.isEmpty(); }

    static QString filePath(const QString &directory, int year);
    // The last 6:00 that went by.
    static QDateTime lastCheckTime(const QDateTime &now);

signals:
    void changed(int year); // a new file is on disk

private:
    void fetchNext();
    void onFinished(QNetworkReply *reply, int year);

    const QString m_address;
    const QString m_directory;
    QNetworkAccessManager m_network;
    QList<int> m_pending; // the years left to ask for; the first one is on its way
    QDateTime m_now;
    QDateTime m_checked; // the last round without failures
    QDateTime m_retryAt;
    int m_failures = 0;
    bool m_failed = false; // in this round
    bool m_online = true;
};
