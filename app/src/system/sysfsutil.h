// SPDX-License-Identifier: MIT
#pragma once

#include <QByteArray>
#include <QFile>
#include <QString>
#include <QtGlobal>

// Small helpers shared by the sysfs-based backends.
namespace sysfs {

// The sysfs root, redirectable for tests and for running on a PC.
inline QString root()
{
    return qEnvironmentVariable("ESPRESSO_SYSFS_ROOT", QStringLiteral("/sys"));
}

// First line of an attribute, trimmed. Returns false if it cannot be read.
inline bool read(const QString &path, QByteArray *value)
{
    QFile file(path);
    if (!file.open(QIODevice::ReadOnly))
        return false;
    *value = file.readLine().trimmed();
    return true;
}

inline bool write(const QString &path, const QByteArray &value)
{
    QFile file(path);
    if (!file.open(QIODevice::WriteOnly))
        return false;
    return file.write(value) == value.size();
}

} // namespace sysfs
