// SPDX-License-Identifier: MIT
#pragma once

#include <QFileSystemWatcher>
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
// The charge manager (espresso-charged, ADR 0004) knows more: it publishes one
// word for the charge state (state=) and a discharge notice counter in
// /run/espresso-charged/state. While that file exists the app shows its state
// and maps it to icons and text, with no charge logic of its own; without it
// (service stopped) it falls back to the sign of the current.
//
// The sysfs root can be redirected with ESPRESSO_SYSFS_ROOT, used by the unit
// tests and to run the app on a PC with a fake battery (app/dev/sysfs); the
// state file with ESPRESSO_CHARGED_STATE.
class Battery : public QObject
{
    Q_OBJECT
    QML_ELEMENT
    QML_SINGLETON
    Q_PROPERTY(bool available READ available NOTIFY levelChanged)
    Q_PROPERTY(int level READ level NOTIFY levelChanged)
    Q_PROPERTY(State state READ state NOTIFY stateChanged)
    Q_PROPERTY(int currentMa READ currentMa NOTIFY currentChanged)
    Q_PROPERTY(PowerState powerState READ powerState NOTIFY stateChanged)
    // What the status bar and the quick panel show (see present()).
    Q_PROPERTY(QString barIcon READ barIcon NOTIFY presentationChanged)
    Q_PROPERTY(QString tileIcon READ tileIcon NOTIFY presentationChanged)
    Q_PROPERTY(QString summary READ summary NOTIFY presentationChanged)
    Q_PROPERTY(bool alarm READ alarm NOTIFY presentationChanged)

public:
    enum State { Unknown, Charging, Discharging, Idle };
    Q_ENUM(State)
    // espresso-charged's state= (ADR 0004 "Published power state");
    // NotManaged while the service does not run.
    enum PowerState { NotManaged, Unplugged, ChargingFast, ChargingSlow, DrainingOnCable, Full,
                      PausedTemp };
    Q_ENUM(PowerState)

    struct Reading {
        bool valid = false;
        int level = -1;     // percent
        long currentUa = 0; // positive while charging
    };
    struct Managed {
        bool valid = false;
        PowerState power = NotManaged;
        long dischargeNotice = 0; // grows each time a notice is due
        int minutesToFull = -1;   // the daemon's estimate while charging; -1: none
    };
    struct Presentation {
        QString barIcon;  // next to the level in the status bar; empty: none
        QString tileIcon; // in the quick panel's battery tile
        QString summary;  // the tile's subtitle
        bool alarm = false; // level and icon in the danger color
    };

    explicit Battery(QObject *parent = nullptr);

    bool available() const { return m_reading.valid; }
    int level() const { return m_reading.level; }
    State state() const { return classify(m_reading); }
    int currentMa() const { return int(m_reading.currentUa / 1000); }
    PowerState powerState() const { return m_managed.power; }
    QString barIcon() const { return m_presentation.barIcon; }
    QString tileIcon() const { return m_presentation.tileIcon; }
    QString summary() const { return m_presentation.summary; }
    bool alarm() const { return m_presentation.alarm; }

    // Pure helpers, unit tested.
    static Reading read(const QString &sysfsRoot);
    static State classify(const Reading &reading);
    static Managed parseState(const QByteArray &text);
    static Presentation present(PowerState power, State fallback, int level,
                                int minutesToFull = -1);
    // "35 min", "1 h 10 min", "3 h": exact under an hour, then rounded to
    // 5 minutes (as the charger screen), so the text does not move each minute.
    static QString duration(int minutes);

signals:
    void levelChanged();
    void stateChanged();
    void currentChanged();
    void presentationChanged();
    // The charge manager raised its discharge notice (ADR 0004 rule 9): the
    // battery started draining after the tablet was on a wall charger.
    void dischargeNoticeRaised();

private:
    void poll();
    void readState();
    void watchState();
    void update(const Reading &reading, const Managed &managed);

    QString m_root;
    QString m_statePath;
    Reading m_reading;
    Managed m_managed;
    Presentation m_presentation;
    bool m_noticeSeen = false; // a first reading only sets the baseline
    long m_notice = 0;
    QFileSystemWatcher m_watcher;
    QTimer m_timer;
};
