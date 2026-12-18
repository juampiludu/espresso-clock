// SPDX-License-Identifier: MIT
#include "network.h"

#include <QDBusArgument>
#include <QDBusConnection>
#include <QDBusMessage>
#include <QDBusObjectPath>
#include <QDBusReply>
#include <QDBusVariant>
#include <QNetworkInterface>

namespace {
constexpr int kRefreshMs = 30000;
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

// First non-loopback IPv4 address of an interface that is up.
QString ipv4Address()
{
    const auto interfaces = QNetworkInterface::allInterfaces();
    for (const QNetworkInterface &iface : interfaces) {
        const auto flags = iface.flags();
        if (!(flags & QNetworkInterface::IsUp) || (flags & QNetworkInterface::IsLoopBack))
            continue;
        for (const QNetworkAddressEntry &entry : iface.addressEntries())
            if (entry.ip().protocol() == QAbstractSocket::IPv4Protocol)
                return entry.ip().toString();
    }
    return {};
}
} // namespace

Network::Network(QObject *parent) : QObject(parent)
{
    QDBusConnection bus = QDBusConnection::systemBus();
    if (bus.isConnected())
        bus.connect(kService, kRoot, kService, QStringLiteral("StateChanged"), this,
                    SLOT(onStateChanged(uint)));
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
    const QVariant state = nmProperty(kRoot, kService, QStringLiteral("State"));
    const bool available = state.isValid();
    const bool connected = available && isConnectedState(state.toUInt());
    QString ssid;
    int strength = 0;

    if (connected) {
        // PrimaryConnection -> its devices -> the WiFi device's access point.
        const QDBusObjectPath active = objectPath(nmProperty(kRoot, kService, QStringLiteral("PrimaryConnection")));
        const QString activeIface = kService + QStringLiteral(".Connection.Active");
        const auto devices = objectPaths(nmProperty(active.path(), activeIface, QStringLiteral("Devices")));
        if (!devices.isEmpty()) {
            const QDBusObjectPath ap = objectPath(nmProperty(
                devices.constFirst().path(), kService + QStringLiteral(".Device.Wireless"),
                QStringLiteral("ActiveAccessPoint")));
            if (!ap.path().isEmpty() && ap.path() != QLatin1String("/")) {
                const QString apIface = kService + QStringLiteral(".AccessPoint");
                ssid = QString::fromUtf8(nmProperty(ap.path(), apIface, QStringLiteral("Ssid")).toByteArray());
                strength = nmProperty(ap.path(), apIface, QStringLiteral("Strength")).toInt();
            }
        }
        if (ssid.isEmpty()) // wired, or not a WiFi device: use the connection name
            ssid = nmProperty(active.path(), activeIface, QStringLiteral("Id")).toString();
    }
    const QString address = connected ? ipv4Address() : QString();

    if (available == m_available && connected == m_connected && ssid == m_ssid
        && barsFor(strength) == barsFor(m_strength) && address == m_address) {
        m_strength = strength; // finer value, but no visible change: no signal
        return;
    }
    m_available = available;
    m_connected = connected;
    m_ssid = ssid;
    m_strength = strength;
    m_address = address;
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
