// SPDX-License-Identifier: MIT
#pragma once

#include <QFutureWatcher>
#include <QObject>
#include <QString>
#include <QStringList>
#include <QTimer>
#include <QVariantList>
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
    Q_PROPERTY(QString quality READ quality NOTIFY changed) // "Señal muy buena"
    // True while Ajustes > Wi-Fi is open: also reads the saved networks, and
    // asks for a scan to know which ones are in range.
    Q_PROPERTY(bool detailed READ detailed WRITE setDetailed NOTIFY detailedChanged)
    // [{name, connected, status}, ...]: the one in use first, then by range.
    Q_PROPERTY(QVariantList saved READ saved NOTIFY savedChanged)

public:
    explicit Network(QObject *parent = nullptr);

    bool available() const { return m_available; }
    bool connected() const { return m_connected; }
    QString ssid() const { return m_ssid; }
    int strength() const { return m_strength; }
    int bars() const { return barsFor(m_strength); }
    QString address() const { return m_address; }
    QString quality() const { return qualityFor(m_strength); }
    bool detailed() const { return m_detailed; }
    void setDetailed(bool detailed);
    QVariantList saved() const { return m_saved; }

    // What one query returns; built on the worker thread.
    struct Snapshot {
        bool available = false;
        bool connected = false;
        QString ssid;
        int strength = 0;
        QString address;
        bool detailed = false;    // the two lists below were asked for
        QStringList savedNames;   // SSIDs with a saved connection
        QStringList inRange;      // SSIDs of the last scan
    };

    // Pure helpers, unit tested.
    static int barsFor(int strength);
    static bool isConnectedState(uint nmState);
    static QString qualityFor(int strength);
    static QVariantList savedList(const Snapshot &snapshot);

signals:
    void changed();
    void detailedChanged();
    void savedChanged();

private slots:
    void onStateChanged(uint state);

private:
    void refresh();
    void apply(const Snapshot &next);
    static Snapshot query(bool detailed); // worker thread: D-Bus + interfaces only, no members

    QTimer m_timer;
    QFutureWatcher<Snapshot> m_watcher;
    bool m_refreshAgain = false;
    bool m_detailed = false;
    QVariantList m_saved;
    bool m_available = false;
    bool m_connected = false;
    QString m_ssid;
    int m_strength = 0;
    QString m_address;
};
