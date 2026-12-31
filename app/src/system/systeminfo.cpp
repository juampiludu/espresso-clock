// SPDX-License-Identifier: MIT
#include "systeminfo.h"

#include "sysfsutil.h"

#include <QDir>
#include <QFile>
#include <QStorageInfo>
#include <QSysInfo>

namespace {
constexpr int kRefreshMs = 5000;
constexpr int kHotCelsius = 75;
} // namespace

SystemInfo::SystemInfo(QObject *parent)
    : QObject(parent), m_kernel(QSysInfo::kernelVersion()), m_os(QSysInfo::prettyProductName())
{
    m_timer.setInterval(kRefreshMs);
    connect(&m_timer, &QTimer::timeout, this, &SystemInfo::refresh);
    refresh();
}

void SystemInfo::setActive(bool active)
{
    if (active == m_timer.isActive())
        return;
    if (active) {
        refresh();
        m_timer.start();
    } else {
        m_timer.stop();
    }
    emit activeChanged();
}

void SystemInfo::refresh()
{
    // CPU temperature: the thermal zone of type "cpu_thermal" (millidegrees).
    const QDir zones(sysfs::root() + QStringLiteral("/class/thermal"));
    for (const QString &zone : zones.entryList({QStringLiteral("thermal_zone*")}, QDir::Dirs, QDir::Name)) {
        QByteArray type, temp;
        if (sysfs::read(zones.filePath(zone) + QStringLiteral("/type"), &type)
            && type.contains("cpu") && sysfs::read(zones.filePath(zone) + QStringLiteral("/temp"), &temp)) {
            m_cpuTemperature = qRound(temp.toDouble() / 1000.0);
            break;
        }
    }

    QFile meminfo(QStringLiteral("/proc/meminfo"));
    if (meminfo.open(QIODevice::ReadOnly))
        m_memory = parseMeminfo(meminfo.readAll());

    const QStorageInfo root = QStorageInfo::root();
    m_storageTotalGb = root.bytesTotal() / 1e9;
    m_storageUsedGb = (root.bytesTotal() - root.bytesAvailable()) / 1e9;

    QFile uptime(QStringLiteral("/proc/uptime"));
    if (uptime.open(QIODevice::ReadOnly))
        m_uptimeSeconds = qint64(uptime.readAll().split(' ').value(0).toDouble());

    emit changed();
}

SystemInfo::Memory SystemInfo::parseMeminfo(const QByteArray &text)
{
    Memory memory;
    for (const QByteArray &line : text.split('\n')) {
        const QList<QByteArray> parts = line.simplified().split(' ');
        if (parts.size() < 2)
            continue;
        if (parts.at(0) == "MemTotal:")
            memory.totalKb = parts.at(1).toLongLong();
        else if (parts.at(0) == "MemAvailable:")
            memory.availableKb = parts.at(1).toLongLong();
    }
    return memory;
}

QString SystemInfo::formatUptime(qint64 seconds)
{
    const qint64 minutes = seconds / 60;
    const qint64 hours = minutes / 60;
    const qint64 days = hours / 24;
    if (days > 0)
        return QStringLiteral("%1 %2 y %3 h")
            .arg(days).arg(days == 1 ? QStringLiteral("día") : QStringLiteral("días")).arg(hours % 24);
    if (hours > 0)
        return QStringLiteral("%1 h %2 min").arg(hours).arg(minutes % 60);
    return QStringLiteral("%1 min").arg(minutes);
}

QString SystemInfo::formatTemperature(int celsius)
{
    if (celsius < 0)
        return QStringLiteral("—");
    return QStringLiteral("%1 °C · %2").arg(celsius)
        .arg(celsius >= kHotCelsius ? QStringLiteral("Alta") : QStringLiteral("Normal"));
}

QString SystemInfo::formatGb(double gb)
{
    QString number = QString::number(gb, 'f', 1);
    if (number.endsWith(QLatin1String(".0")))
        number.chop(2);
    return number.replace(u'.', u',') + QStringLiteral(" GB");
}

QString SystemInfo::memoryLabel() const
{
    return QStringLiteral("%1 MB de %2 MB").arg(memoryUsedMb()).arg(memoryTotalMb());
}

QString SystemInfo::storageLabel() const
{
    return QStringLiteral("%1 de %2").arg(formatGb(m_storageUsedGb), formatGb(m_storageTotalGb));
}
