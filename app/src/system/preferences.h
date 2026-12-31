// SPDX-License-Identifier: MIT
#pragma once

#include <QJsonObject>
#include <QObject>
#include <QString>
#include <QTimer>
#include <QtQml/qqmlregistration.h>

// What the user chose, kept across restarts.
//
// The single source of truth for these choices: the UI writes here, and
// Theme and Orientation follow through bindings. The file is one small JSON
// object with only the keys the user has changed; a missing key is the
// default, so a default can still change in a later version.
//
// Reading never fails: no file, broken JSON, a value of the wrong type or an
// unknown palette all mean "the default". Unknown keys are written back
// untouched (an older version keeps what a newer one saved).
//
// Writing waits kSaveDelayMs after the last change, so playing with a switch
// writes once, and replaces the file atomically (QSaveFile): a power cut
// leaves the old file or the new one, never half of one. Closing the app
// writes what is still waiting.
//
// Brightness is not here: systemd-backlight already saves and restores it.
//
// Configuration (environment):
//   ESPRESSO_PREFERENCES  the file (default /var/lib/espresso-clock/preferences.json)
//   ESPRESSO_NIGHT=0|1    night mode for this run; not saved (screenshots)
class Preferences : public QObject
{
    Q_OBJECT
    QML_ELEMENT
    QML_SINGLETON
    // A palette id, or empty for "Automático" (the photo decides).
    Q_PROPERTY(QString palette READ palette WRITE setPalette NOTIFY paletteChanged)
    Q_PROPERTY(bool night READ night WRITE setNight NOTIFY nightChanged)
    Q_PROPERTY(bool hour24 READ hour24 WRITE setHour24 NOTIFY hour24Changed)
    Q_PROPERTY(bool autoRotate READ autoRotate WRITE setAutoRotate NOTIFY autoRotateChanged)
    // Which way up the screen was when the rotation was locked.
    Q_PROPERTY(bool lockedUpsideDown READ lockedUpsideDown WRITE setLockedUpsideDown NOTIFY lockedUpsideDownChanged)

public:
    static constexpr int kSaveDelayMs = 500;

    explicit Preferences(QObject *parent = nullptr);
    ~Preferences() override;

    QString palette() const { return m_palette; }
    void setPalette(const QString &id);
    bool night() const { return m_night; }
    void setNight(bool night);
    bool hour24() const { return m_hour24; }
    void setHour24(bool hour24);
    bool autoRotate() const { return m_autoRotate; }
    void setAutoRotate(bool on);
    bool lockedUpsideDown() const { return m_lockedUpsideDown; }
    void setLockedUpsideDown(bool upsideDown);

    // Turns the rotation lock on or off. A lock keeps the screen as it is now,
    // also after a restart.
    Q_INVOKABLE void toggleAutoRotate(bool upsideDownNow);

signals:
    void paletteChanged();
    void nightChanged();
    void hour24Changed();
    void autoRotateChanged();
    void lockedUpsideDownChanged();

private:
    void load();
    void save();
    void store(const QString &key, const QJsonValue &value);

    QString m_path;
    QJsonObject m_json; // the file's contents plus the changes not yet written
    QTimer m_saveTimer;
    QString m_palette;
    bool m_night = false;
    bool m_hour24 = true;
    bool m_autoRotate = true;
    bool m_lockedUpsideDown = false;
};
