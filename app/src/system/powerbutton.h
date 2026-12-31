// SPDX-License-Identifier: MIT
#pragma once

#include <QObject>
#include <QTimer>
#include <QtQml/qqmlregistration.h>

class QSocketNotifier;

// The tablet's power button, read straight from the kernel (evdev).
//
// A short press is told on release, once it is known to be short; a long one
// as soon as kLongPressMs pass, with the finger still down. What they do is the
// UI's business (Main.qml). logind leaves the key alone: Nura's logind.conf has
// HandlePowerKey=ignore. Holding it for several seconds is still the hardware's
// own power off.
//
// ESPRESSO_POWER_KEY  the input device (default: the tablet's gpio-keys, which
//                     no PC has; the tests use a pipe)
class PowerButton : public QObject
{
    Q_OBJECT
    QML_ELEMENT
    QML_SINGLETON
    Q_PROPERTY(bool available READ available CONSTANT)

public:
    static constexpr int kLongPressMs = 1000;

    explicit PowerButton(QObject *parent = nullptr);
    ~PowerButton() override;

    bool available() const { return m_fd >= 0; }

signals:
    void shortPressed();
    void longPressed();

private:
    void readEvents();

    int m_fd = -1;
    QSocketNotifier *m_notifier = nullptr;
    QTimer m_hold; // runs while the key is down and the press is still short
};
