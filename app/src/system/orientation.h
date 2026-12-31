// SPDX-License-Identifier: MIT
#pragma once

#include <QObject>
#include <QString>
#include <QTimer>
#include <QtQml/qqmlregistration.h>

// Which way up the tablet stands, from the BMA254 accelerometer (IIO).
//
// The clock is always landscape, so only two answers matter: the normal way
// up or upside down (rotated 180°). The UI rotates itself; touch follows
// because QML maps input through item transforms.
//
// Gravity is ~9.8 m/s² along the axis pointing down. Lying flat (gravity on Z)
// or tilted ambiguously keeps the last orientation, and a change must hold
// for two samples in a row, so the screen does not flip while being moved.
class Orientation : public QObject
{
    Q_OBJECT
    QML_ELEMENT
    QML_SINGLETON
    Q_PROPERTY(bool available READ available CONSTANT)
    // Writable to restore a locked orientation at start.
    Q_PROPERTY(bool upsideDown READ upsideDown WRITE setUpsideDown NOTIFY upsideDownChanged)
    // Rotation lock ("Girar pantalla" off): stop reading the accelerometer
    // and keep the current orientation, as phones do.
    Q_PROPERTY(bool enabled READ enabled WRITE setEnabled NOTIFY enabledChanged)
    // Last sample in m/s², for diagnostics and calibration.
    Q_PROPERTY(QString vector READ vector NOTIFY sampled)

public:
    enum Reading { Indeterminate, Normal, UpsideDown };

    struct Axis {
        int index = 0;   // 0 = x, 1 = y, 2 = z
        int upSign = -1; // sign of gravity on that axis when standing normally
    };

    explicit Orientation(QObject *parent = nullptr);

    bool available() const { return !m_dir.isEmpty(); }
    bool upsideDown() const { return m_upsideDown; }
    void setUpsideDown(bool upsideDown);
    bool enabled() const { return m_enabled; }
    void setEnabled(bool enabled);
    QString vector() const { return m_vector; }

    // Pure helpers, unit tested.
    static Axis parseAxis(const QString &spec); // "x+", "y-", ...
    static Reading classify(double x, double y, double z, const Axis &axis);

signals:
    void upsideDownChanged();
    void enabledChanged();
    void sampled();

private:
    void sample();

    QString m_dir;
    double m_scale = 1.0;
    Axis m_axis;
    QTimer m_timer;
    bool m_upsideDown = false;
    bool m_enabled = true;
    Reading m_candidate = Indeterminate;
    int m_streak = 0;
    QString m_vector;
};
