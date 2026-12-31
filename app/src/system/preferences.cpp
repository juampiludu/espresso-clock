// SPDX-License-Identifier: MIT
#include "preferences.h"

#include "palettetable.h"

#include <QDir>
#include <QFile>
#include <QFileInfo>
#include <QJsonDocument>
#include <QSaveFile>

#include <algorithm>

namespace {
const QString kPalette = QStringLiteral("palette");
const QString kNight = QStringLiteral("night");
const QString kHour24 = QStringLiteral("hour24");
const QString kAutoRotate = QStringLiteral("autoRotate");
const QString kLockedUpsideDown = QStringLiteral("lockedUpsideDown");

bool isPalette(const QString &id)
{
    const auto &all = PaletteTable::all();
    return id.isEmpty()
        || std::any_of(all.begin(), all.end(), [&](const PaletteTable::Entry &e) { return e.id == id; });
}
} // namespace

Preferences::Preferences(QObject *parent)
    : QObject(parent),
      m_path(qEnvironmentVariable("ESPRESSO_PREFERENCES",
                                  QStringLiteral("/var/lib/espresso-clock/preferences.json")))
{
    m_saveTimer.setSingleShot(true);
    m_saveTimer.setInterval(kSaveDelayMs);
    connect(&m_saveTimer, &QTimer::timeout, this, &Preferences::save);
    load();
    if (!qEnvironmentVariableIsEmpty("ESPRESSO_NIGHT"))
        m_night = qEnvironmentVariableIntValue("ESPRESSO_NIGHT") != 0;
}

Preferences::~Preferences()
{
    if (m_saveTimer.isActive())
        save();
}

void Preferences::load()
{
    QFile file(m_path);
    if (!file.open(QIODevice::ReadOnly))
        return; // the first run
    QJsonParseError error;
    const QJsonDocument document = QJsonDocument::fromJson(file.readAll(), &error);
    if (!document.isObject()) {
        qWarning("Preferences: %s is not a JSON object (%s), using the defaults", qPrintable(m_path),
                 qPrintable(error.errorString()));
        return;
    }
    m_json = document.object();
    // toBool() and toString() give the default for a missing or mistyped value.
    // value() and not []: on a non-const object, [] adds the key as null.
    if (const QString id = m_json.value(kPalette).toString(); isPalette(id))
        m_palette = id;
    m_night = m_json.value(kNight).toBool(m_night);
    m_hour24 = m_json.value(kHour24).toBool(m_hour24);
    m_autoRotate = m_json.value(kAutoRotate).toBool(m_autoRotate);
    m_lockedUpsideDown = m_json.value(kLockedUpsideDown).toBool(m_lockedUpsideDown);
}

void Preferences::save()
{
    m_saveTimer.stop();
    QDir().mkpath(QFileInfo(m_path).path());
    QSaveFile file(m_path);
    if (!file.open(QIODevice::WriteOnly) || file.write(QJsonDocument(m_json).toJson()) < 0 || !file.commit())
        qWarning("Preferences: cannot write %s: %s", qPrintable(m_path), qPrintable(file.errorString()));
}

void Preferences::store(const QString &key, const QJsonValue &value)
{
    m_json[key] = value;
    m_saveTimer.start(); // again from zero on every change
}

void Preferences::setPalette(const QString &id)
{
    if (id == m_palette || !isPalette(id))
        return;
    m_palette = id;
    store(kPalette, id);
    emit paletteChanged();
}

void Preferences::setNight(bool night)
{
    if (night == m_night)
        return;
    m_night = night;
    store(kNight, night);
    emit nightChanged();
}

void Preferences::setHour24(bool hour24)
{
    if (hour24 == m_hour24)
        return;
    m_hour24 = hour24;
    store(kHour24, hour24);
    emit hour24Changed();
}

void Preferences::setAutoRotate(bool on)
{
    if (on == m_autoRotate)
        return;
    m_autoRotate = on;
    store(kAutoRotate, on);
    emit autoRotateChanged();
}

void Preferences::toggleAutoRotate(bool upsideDownNow)
{
    setLockedUpsideDown(upsideDownNow);
    setAutoRotate(!m_autoRotate);
}

void Preferences::setLockedUpsideDown(bool upsideDown)
{
    if (upsideDown == m_lockedUpsideDown)
        return;
    m_lockedUpsideDown = upsideDown;
    store(kLockedUpsideDown, upsideDown);
    emit lockedUpsideDownChanged();
}
