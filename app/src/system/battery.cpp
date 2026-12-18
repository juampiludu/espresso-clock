// SPDX-License-Identifier: MIT
#include "battery.h"

#include <QDir>
#include <QFile>
#include <QtGlobal>

namespace {
constexpr int kPollMs = 30000;
// Below this magnitude the battery is neither charging nor discharging.
constexpr long kIdleBandUa = 20000;

// Reads the first line of a sysfs attribute. Returns false if it is missing.
bool readAttribute(const QString &path, QByteArray *value)
{
    QFile file(path);
    if (!file.open(QIODevice::ReadOnly))
        return false;
    *value = file.readLine().trimmed();
    return true;
}
} // namespace

Battery::Battery(QObject *parent)
    : QObject(parent),
      m_root(qEnvironmentVariable("ESPRESSO_SYSFS_ROOT", QStringLiteral("/sys")))
{
    m_timer.setInterval(kPollMs);
    connect(&m_timer, &QTimer::timeout, this, &Battery::poll);
    m_timer.start();
    poll();
}

void Battery::poll()
{
    const Reading next = read(m_root);
    const bool levelDiffers = next.valid != m_reading.valid || next.level != m_reading.level;
    const bool stateDiffers = classify(next) != classify(m_reading);
    const bool currentDiffers = next.currentUa / 1000 != m_reading.currentUa / 1000;
    m_reading = next;

    // Separate signals: the status bar only redraws when the level or the
    // state change, not every time the current wobbles by a few mA.
    if (levelDiffers)
        emit levelChanged();
    if (stateDiffers)
        emit stateChanged();
    if (currentDiffers)
        emit currentChanged();
}

Battery::Reading Battery::read(const QString &sysfsRoot)
{
    Reading reading;
    const QDir supplies(sysfsRoot + QStringLiteral("/class/power_supply"));
    const QStringList names = supplies.entryList(QDir::Dirs | QDir::NoDotAndDotDot, QDir::Name);
    for (const QString &name : names) {
        const QString dir = supplies.filePath(name);
        QByteArray value;
        if (!readAttribute(dir + QStringLiteral("/type"), &value) || value != "Battery")
            continue;

        bool ok = false;
        if (readAttribute(dir + QStringLiteral("/capacity"), &value)) {
            const int level = value.toInt(&ok);
            if (ok)
                reading.level = qBound(0, level, 100);
        }
        // current_avg is smoother; current_now is the fallback.
        if (readAttribute(dir + QStringLiteral("/current_avg"), &value)
            || readAttribute(dir + QStringLiteral("/current_now"), &value)) {
            const long current = value.toLong(&ok);
            if (ok)
                reading.currentUa = current;
        }
        reading.valid = reading.level >= 0;
        break;
    }
    return reading;
}

Battery::State Battery::classify(const Reading &reading)
{
    if (!reading.valid)
        return Unknown;
    if (reading.currentUa > kIdleBandUa)
        return Charging;
    if (reading.currentUa < -kIdleBandUa)
        return Discharging;
    return Idle;
}
