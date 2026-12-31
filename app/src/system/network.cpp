// SPDX-License-Identifier: MIT
#include "network.h"

#include <QDBusArgument>
#include <QDBusConnection>
#include <QDBusMessage>
#include <QDBusMetaType>
#include <QDBusObjectPath>
#include <QDBusReply>
#include <QDBusVariant>
#include <QNetworkInterface>
#include <QThreadPool>
#include <QtConcurrent/QtConcurrentRun>

#include <algorithm>

namespace {
constexpr int kRefreshMs = 30000;
constexpr int kDetailedRefreshMs = 5000;
const QString kService = QStringLiteral("org.freedesktop.NetworkManager");
const QString kRoot = QStringLiteral("/org/freedesktop/NetworkManager");

// Reads one D-Bus property (org.freedesktop.DBus.Properties.Get).
QVariant nmProperty(const QString &path, const QString &interface, const QString &name)
{
    QDBusMessage call = QDBusMessage::createMethodCall(
        kService, path, QStringLiteral("org.freedesktop.DBus.Properties"), QStringLiteral("Get"));
    call << interface << name;
    const QDBusReply<QDBusVariant> reply = QDBusConnection::systemBus().call(call, QDBus::Block, 2000);
    return reply.isValid() ? reply.value().variant() : QVariant();
}

// A connection's settings: {"802-11-wireless": {"ssid": ...}, ...}, no secrets.
using NmSettings = QMap<QString, QVariantMap>;

QDBusObjectPath objectPath(const QVariant &value)
{
    return value.value<QDBusObjectPath>();
}

QList<QDBusObjectPath> objectPaths(const QVariant &value)
{
    if (value.canConvert<QDBusArgument>())
        return qdbus_cast<QList<QDBusObjectPath>>(value.value<QDBusArgument>());
    return value.value<QList<QDBusObjectPath>>();
}

// The names of the saved WiFi networks. A phone's list has each name once,
// even if NetworkManager has several connections for it.
QStringList savedWifiNames()
{
    const QString service = kService + QStringLiteral(".Settings");
    QStringList names;
    for (const QDBusObjectPath &path :
         objectPaths(nmProperty(kRoot + QStringLiteral("/Settings"), service, QStringLiteral("Connections")))) {
        const QDBusMessage call = QDBusMessage::createMethodCall(
            kService, path.path(), service + QStringLiteral(".Connection"), QStringLiteral("GetSettings"));
        const QDBusReply<NmSettings> reply = QDBusConnection::systemBus().call(call, QDBus::Block, 2000);
        const QString name = QString::fromUtf8(reply.value().value(QStringLiteral("802-11-wireless"))
                                                   .value(QStringLiteral("ssid")).toByteArray());
        if (!name.isEmpty() && !names.contains(name))
            names.append(name);
    }
    return names;
}

// The networks the WiFi device saw in its last scan.
QStringList wifiNamesInRange()
{
    QStringList names;
    for (const QDBusObjectPath &device : objectPaths(nmProperty(kRoot, kService, QStringLiteral("Devices")))) {
        const QVariant points = nmProperty(device.path(), kService + QStringLiteral(".Device.Wireless"),
                                           QStringLiteral("AccessPoints"));
        for (const QDBusObjectPath &point : objectPaths(points))
            names.append(QString::fromUtf8(nmProperty(point.path(), kService + QStringLiteral(".AccessPoint"),
                                                      QStringLiteral("Ssid")).toByteArray()));
    }
    return names;
}

// Asks every WiFi device for a scan. NetworkManager refuses it if there was one
// a moment ago, which is fine; the answer shows up in a later refresh.
void requestScan()
{
    for (const QDBusObjectPath &device : objectPaths(nmProperty(kRoot, kService, QStringLiteral("Devices")))) {
        QDBusMessage call = QDBusMessage::createMethodCall(
            kService, device.path(), kService + QStringLiteral(".Device.Wireless"), QStringLiteral("RequestScan"));
        call << QVariantMap();
        QDBusConnection::systemBus().call(call, QDBus::NoBlock);
    }
}

// IPv4 address of a network interface by name (e.g. "wlan0"). Looking it up
// by the active device's interface matters here: the tablet also has usb0
// (172.16.42.1), which is up but is not the WiFi.
QString ipv4Address(const QString &interfaceName)
{
    const QNetworkInterface iface = QNetworkInterface::interfaceFromName(interfaceName);
    for (const QNetworkAddressEntry &entry : iface.addressEntries())
        if (entry.ip().protocol() == QAbstractSocket::IPv4Protocol)
            return entry.ip().toString();
    return {};
}
} // namespace

Network::Network(QObject *parent) : QObject(parent)
{
    qDBusRegisterMetaType<NmSettings>();
    QDBusConnection bus = QDBusConnection::systemBus();
    if (bus.isConnected())
        bus.connect(kService, kRoot, kService, QStringLiteral("StateChanged"), this,
                    SLOT(onStateChanged(uint)));
    connect(&m_watcher, &QFutureWatcher<Snapshot>::finished, this, [this] {
        apply(m_watcher.result());
        if (m_refreshAgain) { // something changed while we were querying
            m_refreshAgain = false;
            refresh();
        }
    });
    m_timer.setInterval(kRefreshMs);
    connect(&m_timer, &QTimer::timeout, this, &Network::refresh);
    m_timer.start();
    refresh();
}

void Network::onStateChanged(uint)
{
    refresh();
}

void Network::refresh()
{
    if (m_watcher.isRunning()) {
        m_refreshAgain = true;
        return;
    }
    m_watcher.setFuture(QtConcurrent::run(&Network::query, m_detailed));
}

void Network::setDetailed(bool detailed)
{
    if (detailed == m_detailed)
        return;
    m_detailed = detailed;
    m_timer.start(detailed ? kDetailedRefreshMs : kRefreshMs);
    emit detailedChanged();
    if (detailed) {
        QThreadPool::globalInstance()->start(&requestScan);
        refresh();
    }
}

Network::Snapshot Network::query(bool detailed)
{
    Snapshot s;
    const QVariant state = nmProperty(kRoot, kService, QStringLiteral("State"));
    s.available = state.isValid();
    s.detailed = detailed && s.available;
    if (s.detailed) {
        s.savedNames = savedWifiNames();
        s.inRange = wifiNamesInRange();
    }
    s.connected = s.available && isConnectedState(state.toUInt());
    if (!s.connected)
        return s;

    // PrimaryConnection -> its device -> interface name and, for WiFi, the
    // access point's name and signal strength.
    const QDBusObjectPath active = objectPath(nmProperty(kRoot, kService, QStringLiteral("PrimaryConnection")));
    const QString activeIface = kService + QStringLiteral(".Connection.Active");
    const auto devices = objectPaths(nmProperty(active.path(), activeIface, QStringLiteral("Devices")));
    if (!devices.isEmpty()) {
        const QString device = devices.constFirst().path();
        const QString interfaceName =
            nmProperty(device, kService + QStringLiteral(".Device"), QStringLiteral("Interface")).toString();
        s.address = ipv4Address(interfaceName);
        const QDBusObjectPath ap = objectPath(nmProperty(
            device, kService + QStringLiteral(".Device.Wireless"), QStringLiteral("ActiveAccessPoint")));
        if (!ap.path().isEmpty() && ap.path() != QLatin1String("/")) {
            const QString apIface = kService + QStringLiteral(".AccessPoint");
            s.ssid = QString::fromUtf8(nmProperty(ap.path(), apIface, QStringLiteral("Ssid")).toByteArray());
            s.strength = nmProperty(ap.path(), apIface, QStringLiteral("Strength")).toInt();
        }
    }
    if (s.ssid.isEmpty()) // wired, or not a WiFi device: use the connection name
        s.ssid = nmProperty(active.path(), activeIface, QStringLiteral("Id")).toString();
    return s;
}

void Network::apply(const Snapshot &next)
{
    const bool visible = next.available != m_available || next.connected != m_connected
                         || next.ssid != m_ssid || barsFor(next.strength) != barsFor(m_strength)
                         || next.address != m_address;
    m_available = next.available;
    m_connected = next.connected;
    m_ssid = next.ssid;
    m_strength = next.strength;
    m_address = next.address;
    if (next.detailed) {
        const QVariantList saved = savedList(next);
        if (saved != m_saved) {
            m_saved = saved;
            emit savedChanged();
        }
    }
    if (visible) // a finer strength alone is not worth a redraw
        emit changed();
}

int Network::barsFor(int strength)
{
    if (strength >= 67)
        return 3;
    if (strength >= 34)
        return 2;
    if (strength > 0)
        return 1;
    return 0;
}

bool Network::isConnectedState(uint nmState)
{
    // NM_STATE_CONNECTED_LOCAL = 50, _SITE = 60, _GLOBAL = 70.
    return nmState >= 50;
}

QString Network::qualityFor(int strength)
{
    switch (barsFor(strength)) {
    case 3: return QStringLiteral("Señal muy buena");
    case 2: return QStringLiteral("Señal buena");
    case 1: return QStringLiteral("Señal débil");
    default: return QString();
    }
}

QVariantList Network::savedList(const Snapshot &s)
{
    const auto rank = [&](const QString &name) {
        return s.connected && name == s.ssid ? 0 : s.inRange.contains(name) ? 1 : 2;
    };
    QStringList names = s.savedNames;
    std::sort(names.begin(), names.end(), [&](const QString &a, const QString &b) {
        return rank(a) != rank(b) ? rank(a) < rank(b) : a.localeAwareCompare(b) < 0;
    });
    static const char *const kStatus[] = {"Conectada", "Al alcance", "No está al alcance"};
    QVariantList list;
    for (const QString &name : names)
        list.append(QVariantMap{{QStringLiteral("name"), name},
                                {QStringLiteral("connected"), rank(name) == 0},
                                {QStringLiteral("status"), QString::fromUtf8(kStatus[rank(name)])}});
    return list;
}
