// SPDX-License-Identifier: MIT
#pragma once

#include <QObject>
#include <QString>
#include <QTimer>
#include <QtQml/qqmlregistration.h>

// Health numbers for the Ajustes tab and "Acerca de la tablet": CPU temperature, memory, storage,
// uptime and kernel version.
//
// It only polls while someone looks: QML sets `active` when the screen is
// visible, so the rest of the time this costs nothing.
class SystemInfo : public QObject
{
    Q_OBJECT
    QML_ELEMENT
    QML_SINGLETON
    Q_PROPERTY(bool active READ active WRITE setActive NOTIFY activeChanged)
    Q_PROPERTY(int cpuTemperature READ cpuTemperature NOTIFY changed) // °C, -1 if unknown
    Q_PROPERTY(int memoryUsedMb READ memoryUsedMb NOTIFY changed)
    Q_PROPERTY(int memoryTotalMb READ memoryTotalMb NOTIFY changed)
    Q_PROPERTY(double storageUsedGb READ storageUsedGb NOTIFY changed)
    Q_PROPERTY(double storageTotalGb READ storageTotalGb NOTIFY changed)
    Q_PROPERTY(QString uptime READ uptime NOTIFY changed)
    // The same numbers, written out: "52 °C · Normal", "140 MB de 987 MB",
    // "1,2 GB de 4 GB".
    Q_PROPERTY(QString temperatureLabel READ temperatureLabel NOTIFY changed)
    Q_PROPERTY(QString memoryLabel READ memoryLabel NOTIFY changed)
    Q_PROPERTY(QString storageLabel READ storageLabel NOTIFY changed)
    Q_PROPERTY(QString kernel READ kernel CONSTANT)
    Q_PROPERTY(QString os READ os CONSTANT) // "Nura v26.12"

public:
    struct Memory {
        qint64 totalKb = 0;
        qint64 availableKb = 0;
    };

    explicit SystemInfo(QObject *parent = nullptr);

    bool active() const { return m_timer.isActive(); }
    void setActive(bool active);
    int cpuTemperature() const { return m_cpuTemperature; }
    int memoryUsedMb() const { return int((m_memory.totalKb - m_memory.availableKb) / 1024); }
    int memoryTotalMb() const { return int(m_memory.totalKb / 1024); }
    double storageUsedGb() const { return m_storageUsedGb; }
    double storageTotalGb() const { return m_storageTotalGb; }
    QString uptime() const { return formatUptime(m_uptimeSeconds); }
    QString temperatureLabel() const { return formatTemperature(m_cpuTemperature); }
    QString memoryLabel() const;
    QString storageLabel() const;
    QString kernel() const { return m_kernel; }
    QString os() const { return m_os; }

    // Pure helpers, unit tested.
    static Memory parseMeminfo(const QByteArray &text);
    static QString formatUptime(qint64 seconds);  // "3 días y 4 h"
    static QString formatTemperature(int celsius); // the CPU's; "—" if unknown
    static QString formatGb(double gb);            // "1,2 GB", "4 GB"

signals:
    void activeChanged();
    void changed();

private:
    void refresh();

    QTimer m_timer;
    int m_cpuTemperature = -1;
    Memory m_memory;
    double m_storageUsedGb = 0;
    double m_storageTotalGb = 0;
    qint64 m_uptimeSeconds = 0;
    QString m_kernel;
    QString m_os;
};
