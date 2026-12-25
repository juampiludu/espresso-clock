// SPDX-License-Identifier: MIT
#include "power.h"

#include <QDBusConnection>
#include <QDBusConnectionInterface>
#include <QDBusMessage>
#include <QDBusPendingCallWatcher>
#include <QDBusPendingReply>

namespace {
const QString kService = QStringLiteral("org.freedesktop.login1");
const QString kPath = QStringLiteral("/org/freedesktop/login1");
const QString kInterface = QStringLiteral("org.freedesktop.login1.Manager");
} // namespace

Power::Power(QObject *parent) : QObject(parent)
{
    const QDBusConnection bus = QDBusConnection::systemBus();
    m_available = bus.isConnected() && bus.interface()
                  && bus.interface()->isServiceRegistered(kService).value();
}

void Power::powerOff()
{
    call("PowerOff");
}

void Power::reboot()
{
    call("Reboot");
}

void Power::rebootInto(const QString &target)
{
    if (target != QLatin1String("recovery") && target != QLatin1String("download")) {
        qWarning("Power: unknown reboot target %s", qPrintable(target));
        return;
    }
    if (qEnvironmentVariableIsSet("ESPRESSO_DRY_POWER")) {
        qInfo("Power: SetRebootParameter %s, then Reboot (dry run)", qPrintable(target));
        return;
    }
    QDBusMessage message = QDBusMessage::createMethodCall(kService, kPath, kInterface,
                                                          QStringLiteral("SetRebootParameter"));
    message << target;
    // Reboot only once the parameter is set; otherwise it would boot normally.
    auto *watcher = new QDBusPendingCallWatcher(QDBusConnection::systemBus().asyncCall(message), this);
    connect(watcher, &QDBusPendingCallWatcher::finished, this, [this, watcher] {
        watcher->deleteLater();
        const QDBusPendingReply<> reply = *watcher;
        if (reply.isError()) {
            qWarning("Power: SetRebootParameter failed: %s", qPrintable(reply.error().message()));
            return;
        }
        call("Reboot");
    });
}

void Power::restartApp()
{
    if (qEnvironmentVariableIsSet("ESPRESSO_DRY_POWER")) {
        qInfo("Power: RestartUnit espresso-clock.service (dry run)");
        return;
    }
    QDBusMessage message = QDBusMessage::createMethodCall(
        QStringLiteral("org.freedesktop.systemd1"), QStringLiteral("/org/freedesktop/systemd1"),
        QStringLiteral("org.freedesktop.systemd1.Manager"), QStringLiteral("RestartUnit"));
    message << QStringLiteral("espresso-clock.service") << QStringLiteral("replace");
    QDBusConnection::systemBus().asyncCall(message);
}

void Power::call(const char *method)
{
    if (qEnvironmentVariableIsSet("ESPRESSO_DRY_POWER")) {
        qInfo("Power: %s (dry run)", method);
        return;
    }
    QDBusMessage message =
        QDBusMessage::createMethodCall(kService, kPath, kInterface, QString::fromLatin1(method));
    message << false; // interactive = false: never wait for a password prompt
    QDBusConnection::systemBus().asyncCall(message);
}
