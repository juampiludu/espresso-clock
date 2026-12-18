// SPDX-License-Identifier: MIT
#pragma once

#include <QObject>
#include <QString>
#include <QTimer>
#include <QtQml/qqmlregistration.h>

// Battery level and charge state, read from sysfs (/sys/class/power_supply).
//
// The mainline kernel has no SMB136 charger driver, so the fuel gauge
// (max170xx_battery) reports status "Unknown". The state is therefore derived
// from the sign of the battery current, like the battery guard does.
//
// The sysfs root can be redirected with ESPRESSO_SYSFS_ROOT, used by the unit
// tests and to run the app on a PC with a fake battery (app/dev/sysfs).
class Battery : public QObject
{
    Q_OBJECT
    QML_ELEMENT
    QML_SINGLETON
    Q_PROPERTY(bool available READ available NOTIFY levelChanged)
    Q_PROPERTY(int level READ level NOTIFY levelChanged)
    Q_PROPERTY(State state READ state NOTIFY stateChanged)
    Q_PROPERTY(int currentMa READ currentMa NOTIFY currentChanged)

public:
    enum State { Unknown, Charging, Discharging, Idle };
    Q_ENUM(State)

    struct Reading {
        bool valid = false;
        int level = -1;     // percent
        long currentUa = 0; // positive while charging
    };

    explicit Battery(QObject *parent = nullptr);

    bool available() const { return m_reading.valid; }
    int level() const { return m_reading.level; }
    State state() const { return classify(m_reading); }
    int currentMa() const { return int(m_reading.currentUa / 1000); }

    // Pure helpers, unit tested.
    static Reading read(const QString &sysfsRoot);
    static State classify(const Reading &reading);

signals:
    void levelChanged();
    void stateChanged();
    void currentChanged();

private:
    void poll();

    QString m_root;
    Reading m_reading;
    QTimer m_timer;
};
