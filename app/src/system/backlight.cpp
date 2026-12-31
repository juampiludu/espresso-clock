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
    if (available() && m_level == 0) // left off: nobody could see the clock
        setLevel((m_maximum + 1) / 2);
}

Backlight::~Backlight()
{
    if (!m_on)
        write(m_level);
}

bool Backlight::write(int value)
{
    if (sysfs::write(m_dir + QStringLiteral("/brightness"), QByteArray::number(value)))
        return true;
    qWarning("Backlight: cannot write %s (not root?)", qPrintable(m_dir));
    return false;
}

void Backlight::setLevel(int level)
{
    const int next = clampLevel(level, m_maximum);
    if (!available() || (next == m_level && m_on) || !write(next))
        return;
    if (next != m_level) {
        m_level = next;
        emit levelChanged();
    }
    if (!m_on) {
        m_on = true;
        emit onChanged();
    }
}

void Backlight::setOn(bool on)
{
    if (!available() || on == m_on || !write(on ? m_level : 0))
        return;
    m_on = on;
    emit onChanged();
}

int Backlight::clampLevel(int level, int maximum)
{
    return qBound(1, level, qMax(1, maximum));
}
