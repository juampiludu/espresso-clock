// SPDX-License-Identifier: MIT
#include "orientation.h"

#include "sysfsutil.h"

#include <QDir>
#include <cmath>

namespace {
constexpr int kSampleMs = 1000;
constexpr int kStableSamples = 2;
// The landscape axis must carry at least this much of gravity (~37°) and
// clearly dominate the other horizontal axis.
constexpr double kMinG = 6.0;
// Calibrated on the device (user, 2026-12-18): in landscape the Y axis carries
// gravity, pointing down (-y) when the clock stands the normal way up; X is the
// portrait axis. Override with ESPRESSO_ORIENTATION_AXIS for calibration.
constexpr char kDefaultAxis[] = "y-";
} // namespace

Orientation::Orientation(QObject *parent) : QObject(parent)
{
    m_axis = parseAxis(qEnvironmentVariable("ESPRESSO_ORIENTATION_AXIS", QLatin1String(kDefaultAxis)));

    const QDir iio(sysfs::root() + QStringLiteral("/bus/iio/devices"));
    for (const QString &name : iio.entryList(QDir::Dirs | QDir::NoDotAndDotDot, QDir::Name)) {
        const QString dir = iio.filePath(name);
        QByteArray value;
        if (QFile::exists(dir + QStringLiteral("/in_accel_x_raw"))
            && sysfs::read(dir + QStringLiteral("/in_accel_scale"), &value)) {
            m_dir = dir;
            m_scale = value.toDouble();
            break;
        }
    }
    if (!available())
        return;
    m_timer.setInterval(kSampleMs);
    connect(&m_timer, &QTimer::timeout, this, &Orientation::sample);
    m_timer.start();
    sample();
}

void Orientation::setEnabled(bool enabled)
{
    if (enabled == m_enabled)
        return;
    m_enabled = enabled;
    m_streak = 0;
    if (available()) {
        if (enabled) {
            m_timer.start();
            sample();
        } else {
            m_timer.stop();
        }
    }
    emit enabledChanged();
}

void Orientation::setUpsideDown(bool upsideDown)
{
    if (upsideDown == m_upsideDown)
        return;
    m_upsideDown = upsideDown;
    emit upsideDownChanged();
}

void Orientation::sample()
{
    double g[3] = {0, 0, 0};
    const char axes[] = {'x', 'y', 'z'};
    for (int i = 0; i < 3; ++i) {
        QByteArray value;
        if (!sysfs::read(m_dir + QStringLiteral("/in_accel_%1_raw").arg(QLatin1Char(axes[i])), &value))
            return;
        g[i] = value.toDouble() * m_scale;
    }
    m_vector = QStringLiteral("x %1 · y %2 · z %3")
                   .arg(g[0], 0, 'f', 1).arg(g[1], 0, 'f', 1).arg(g[2], 0, 'f', 1);
    emit sampled();

    const Reading reading = classify(g[0], g[1], g[2], m_axis);
    if (reading == Indeterminate) {
        m_streak = 0;
        return;
    }
    m_streak = reading == m_candidate ? m_streak + 1 : 1;
    m_candidate = reading;
    if (m_streak >= kStableSamples)
        setUpsideDown(reading == UpsideDown);
}

Orientation::Axis Orientation::parseAxis(const QString &spec)
{
    Axis axis;
    const QString s = spec.trimmed().toLower();
    if (s.size() == 2 && QStringLiteral("xyz").contains(s.at(0)) && (s.at(1) == u'+' || s.at(1) == u'-')) {
        axis.index = s.at(0).unicode() - 'x';
        axis.upSign = s.at(1) == u'+' ? 1 : -1;
    }
    return axis;
}

Orientation::Reading Orientation::classify(double x, double y, double z, const Axis &axis)
{
    const double v[3] = {x, y, z};
    const double along = v[axis.index];
    // The two axes that are not the landscape axis: the other in-screen axis
    // and Z (face up/down) must both be weaker.
    for (int i = 0; i < 3; ++i)
        if (i != axis.index && std::fabs(v[i]) >= std::fabs(along))
            return Indeterminate;
    if (std::fabs(along) < kMinG)
        return Indeterminate;
    return (along > 0) == (axis.upSign > 0) ? Normal : UpsideDown;
}
