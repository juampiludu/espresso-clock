// SPDX-License-Identifier: MIT
#include "power.h"

#include <QDBusConnection>
#include <QDBusConnectionInterface>
#include <QDBusMessage>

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
