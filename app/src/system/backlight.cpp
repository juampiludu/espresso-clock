// SPDX-License-Identifier: MIT
#include "backlight.h"

#include "sysfsutil.h"

#include <QDir>

Backlight::Backlight(QObject *parent) : QObject(parent)
{
    const QDir dir(sysfs::root() + QStringLiteral("/class/backlight"));
    const QStringList devices = dir.entryList(QDir::Dirs | QDir::NoDotAndDotDot, QDir::Name);
    if (devices.isEmpty())
        return;
    m_dir = dir.filePath(devices.constFirst());
    QByteArray value;
    if (sysfs::read(m_dir + QStringLiteral("/max_brightness"), &value))
        m_maximum = value.toInt();
    if (sysfs::read(m_dir + QStringLiteral("/brightness"), &value))
        m_level = value.toInt();
    if (m_maximum <= 0)
        m_dir.clear();
}

void Backlight::setLevel(int level)
{
    const int next = clampLevel(level, m_maximum);
    if (!available() || next == m_level)
        return;
    if (!sysfs::write(m_dir + QStringLiteral("/brightness"), QByteArray::number(next))) {
        qWarning("Backlight: cannot write %s (not root?)", qPrintable(m_dir));
        return;
    }
    m_level = next;
    emit levelChanged();
}

int Backlight::clampLevel(int level, int maximum)
{
    return qBound(1, level, qMax(1, maximum));
}
