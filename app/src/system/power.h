// SPDX-License-Identifier: MIT
#pragma once

#include <QObject>
#include <QtQml/qqmlregistration.h>

// Power off and reboot through systemd-logind over D-Bus
// (org.freedesktop.login1.Manager.PowerOff / Reboot), the same call
// `systemctl poweroff` makes. logind asks polkit whether we may; root may.
// rebootInto("recovery" | "download") first sets logind's reboot parameter
// (SetRebootParameter), the string `systemctl reboot recovery` passes: the
// kernel hands it to the bootloader (patch 0012). restartApp() asks systemd
// to restart our own unit (org.freedesktop.systemd1 RestartUnit).
// ESPRESSO_DRY_POWER=1 only logs what would happen (PC, tests).
class Power : public QObject
{
    Q_OBJECT
    QML_ELEMENT
    QML_SINGLETON
    Q_PROPERTY(bool available READ available CONSTANT)

public:
    explicit Power(QObject *parent = nullptr);

    bool available() const { return m_available; }
    Q_INVOKABLE void powerOff();
    Q_INVOKABLE void reboot();
    Q_INVOKABLE void rebootInto(const QString &target);
    Q_INVOKABLE void restartApp();

private:
    void call(const char *method);
    bool m_available = false;
};
