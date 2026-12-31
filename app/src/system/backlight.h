// SPDX-License-Identifier: MIT
#pragma once

#include <QObject>
#include <QString>
#include <QtQml/qqmlregistration.h>

// Screen brightness through the kernel's backlight class
// (/sys/class/backlight/<device>/brightness, 0..max_brightness; 7 steps here).
//
// Level 0 turns the panel light off, so the UI range is 1..maximum, and `on` is
// what turns the screen off and back on at the same brightness. The light is
// never left off: it comes back when the app closes, and at start if the app
// died with it off.
// systemd-backlight saves the last value at shutdown and restores it at boot.
// Writing needs root (the service runs as root for now; Stage 4.10 moves it
// to a dedicated user with a udev rule).
class Backlight : public QObject
{
    Q_OBJECT
    QML_ELEMENT
    QML_SINGLETON
    Q_PROPERTY(bool available READ available CONSTANT)
    Q_PROPERTY(int maximum READ maximum CONSTANT)
    // The chosen brightness, also while the screen is off.
    Q_PROPERTY(int level READ level WRITE setLevel NOTIFY levelChanged)
    Q_PROPERTY(bool on READ isOn WRITE setOn NOTIFY onChanged)

public:
    explicit Backlight(QObject *parent = nullptr);
    ~Backlight() override;

    bool available() const { return !m_dir.isEmpty(); }
    int maximum() const { return m_maximum; }
    int level() const { return m_level; }
    void setLevel(int level); // turns the screen on too
    bool isOn() const { return m_on; }
    void setOn(bool on);

    // Pure helper, unit tested: keep the light on and within range.
    static int clampLevel(int level, int maximum);

signals:
    void levelChanged();
    void onChanged();

private:
    bool write(int value);

    QString m_dir;
    int m_maximum = 0;
    int m_level = 0;
    bool m_on = true;
};
