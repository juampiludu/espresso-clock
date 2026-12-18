// SPDX-License-Identifier: MIT
#pragma once

#include <QDateTime>
#include <QObject>
#include <QString>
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
    Q_PROPERTY(QString time READ time NOTIFY minuteChanged)
    Q_PROPERTY(QString date READ date NOTIFY minuteChanged)

public:
    explicit Clock(QObject *parent = nullptr);

    QDateTime now() const { return m_now; }
    QString time() const;  // "21:07"
    QString date() const;  // "Viernes, 18 de diciembre"

    // Pure helpers, unit tested.
    static int msUntilNextMinute(const QTime &time);
    static QString formatDate(const QDate &date);

signals:
    void minuteChanged();

private:
    void tick();

    QDateTime m_now;
    QTimer m_timer;
};
