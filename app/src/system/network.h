// SPDX-License-Identifier: MIT
#pragma once

#include <QFutureWatcher>
#include <QObject>
#include <QString>
#include <QTimer>
#include <QtQml/qqmlregistration.h>

// Network state from NetworkManager over D-Bus: whether we are online, the
// WiFi network name and signal strength, and our IPv4 address.
//
// It listens for NetworkManager's StateChanged signal, so connecting and
// disconnecting show up at once, and re-reads the signal strength every 30 s.
//
// The D-Bus queries are blocking calls, so they run on a worker thread
// (QtConcurrent) and the results come back to the GUI thread: the UI never
// waits for NetworkManager.
class Network : public QObject
{
    Q_OBJECT
    QML_ELEMENT
    QML_SINGLETON
    Q_PROPERTY(bool available READ available NOTIFY changed)
    Q_PROPERTY(bool connected READ connected NOTIFY changed)
    Q_PROPERTY(QString ssid READ ssid NOTIFY changed)
    Q_PROPERTY(int strength READ strength NOTIFY changed) // 0..100
    Q_PROPERTY(int bars READ bars NOTIFY changed)         // 0..3
    Q_PROPERTY(QString address READ address NOTIFY changed)

public:
    explicit Network(QObject *parent = nullptr);

    bool available() const { return m_available; }
    bool connected() const { return m_connected; }
    QString ssid() const { return m_ssid; }
    int strength() const { return m_strength; }
    int bars() const { return barsFor(m_strength); }
    QString address() const { return m_address; }

    // What one query returns; built on the worker thread.
    struct Snapshot {
        bool available = false;
        bool connected = false;
        QString ssid;
        int strength = 0;
        QString address;
    };

    // Pure helpers, unit tested.
    static int barsFor(int strength);
    static bool isConnectedState(uint nmState);

signals:
    void changed();

private slots:
    void onStateChanged(uint state);

private:
    void refresh();
    void apply(const Snapshot &next);
    static Snapshot query(); // worker thread: D-Bus + interfaces only, no members

    QTimer m_timer;
    QFutureWatcher<Snapshot> m_watcher;
    bool m_refreshAgain = false;
    bool m_available = false;
    bool m_connected = false;
    QString m_ssid;
    int m_strength = 0;
    QString m_address;
};
