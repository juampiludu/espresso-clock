// SPDX-License-Identifier: MIT
#include "battery.h"

#include <QDir>
#include <QFile>
#include <QFileInfo>
#include <QtGlobal>

namespace {
constexpr int kPollMs = 30000;
// Below this magnitude the battery is neither charging nor discharging.
constexpr long kIdleBandUa = 20000;
// At or below this level, a battery that is not charging is shown in red.
constexpr int kLowLevel = 15;
// The battery's nominal capacity (4000 mAh). Not charge_full_design: that is the
// device tree's value (5333 mAh), which is not this battery's.
constexpr long kNominalUah = 4000000;
// Outside this range the charge manager pauses the charge (ADR 0004).
constexpr int kHotCelsius = 45;
constexpr int kColdCelsius = 0;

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
      m_root(qEnvironmentVariable("ESPRESSO_SYSFS_ROOT", QStringLiteral("/sys"))),
      m_statePath(qEnvironmentVariable("ESPRESSO_CHARGED_STATE",
                                       QStringLiteral("/run/espresso-charged/state")))
{
    m_presentation = present(NotManaged, Unknown, -1);
    // The daemon replaces the file with a rename, only when something
    // changes: watching its directory wakes the app exactly then.
    connect(&m_watcher, &QFileSystemWatcher::directoryChanged, this, &Battery::readState);
    m_timer.setInterval(kPollMs);
    connect(&m_timer, &QTimer::timeout, this, &Battery::poll);
    m_timer.start();
    poll();
}

void Battery::watchState()
{
    // The directory exists only while the service runs: watch it again
    // when it comes back (the poll checks every 30 s).
    const QString dir = QFileInfo(m_statePath).absolutePath();
    if (m_watcher.directories().isEmpty() && QFileInfo::exists(dir))
        m_watcher.addPath(dir);
}

void Battery::poll()
{
    watchState();
    Managed managed;
    QFile file(m_statePath);
    if (file.open(QIODevice::ReadOnly))
        managed = parseState(file.readAll());
    update(read(m_root), managed);
}

void Battery::readState()
{
    watchState();
    Managed managed;
    QFile file(m_statePath);
    if (file.open(QIODevice::ReadOnly))
        managed = parseState(file.readAll());
    update(m_reading, managed);
}

void Battery::update(const Reading &next, const Managed &managed)
{
    const bool levelDiffers = next.valid != m_reading.valid || next.level != m_reading.level;
    const bool stateDiffers = classify(next) != classify(m_reading) || managed.power != m_managed.power;
    const bool currentDiffers = next.currentUa / 1000 != m_reading.currentUa / 1000;
    const bool gaugeDiffers = formatTemperature(next) != formatTemperature(m_reading)
        || next.cycles != m_reading.cycles || next.chargeFullUah != m_reading.chargeFullUah;
    m_reading = next;
    m_managed = managed;

    // The notice is a counter: show it when it grows. The first reading only
    // sets the baseline (an app restart does not repeat an old notice), and a
    // daemon restart starts it again from 0.
    bool raise = false;
    if (managed.valid) {
        raise = m_noticeSeen && managed.dischargeNotice > m_notice;
        m_notice = managed.dischargeNotice;
        m_noticeSeen = true;
    }

    const Presentation shown = present(m_managed.power, classify(m_reading), m_reading.level,
                                       m_managed.minutesToFull, m_managed.cold);
    const bool presentationDiffers = !(shown == m_presentation);
    m_presentation = shown;

    // Separate signals: the status bar only redraws when the level or the
    // state change, not every time the current wobbles by a few mA.
    if (levelDiffers)
        emit levelChanged();
    if (stateDiffers)
        emit stateChanged();
    if (currentDiffers)
        emit currentChanged();
    if (presentationDiffers)
        emit presentationChanged();
    if (gaugeDiffers)
        emit gaugeChanged();
    if (raise)
        emit dischargeNoticeRaised();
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
        if (readAttribute(dir + QStringLiteral("/temp"), &value)) { // tenths of a degree
            const int tenths = value.toInt(&reading.hasTemperature);
            reading.temperature = qRound(tenths / 10.0);
        }
        if (readAttribute(dir + QStringLiteral("/cycle_count"), &value)) {
            const int cycles = value.toInt(&ok);
            if (ok)
                reading.cycles = cycles;
        }
        if (readAttribute(dir + QStringLiteral("/charge_full"), &value))
            reading.chargeFullUah = value.toLong();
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

Battery::Managed Battery::parseState(const QByteArray &text)
{
    static const struct {
        const char *word;
        PowerState power;
    } kWords[] = {
        {"unplugged", Unplugged},         {"charging_fast", ChargingFast},
        {"charging_slow", ChargingSlow},  {"draining_on_cable", DrainingOnCable},
        {"full", Full},                   {"paused_temp", PausedTemp},
    };
    Managed managed;
    for (const QByteArray &line : text.split('\n')) {
        const int eq = line.indexOf('=');
        if (eq <= 0)
            continue;
        const QByteArray key = line.left(eq).trimmed();
        const QByteArray value = line.mid(eq + 1).trimmed();
        if (key == "state") {
            for (const auto &w : kWords) {
                if (value == w.word) {
                    managed.power = w.power;
                    managed.valid = true;
                }
            }
        } else if (key == "charging") {
            managed.cold = value == "paused-cold";
        } else if (key == "discharge_notice") {
            managed.dischargeNotice = value.toLong();
        } else if (key == "minutes_to_full") {
            bool ok = false;
            const int minutes = value.toInt(&ok);
            managed.minutesToFull = ok && minutes >= 0 ? minutes : -1;
        }
    }
    // A word this app does not know yet: behave as without the service.
    if (!managed.valid)
        managed = Managed();
    return managed;
}

QString Battery::duration(int minutes)
{
    if (minutes < 60)
        return QStringLiteral("%1 min").arg(minutes);
    minutes = (minutes + 2) / 5 * 5;
    if (minutes % 60 == 0)
        return QStringLiteral("%1 h").arg(minutes / 60);
    return QStringLiteral("%1 h %2 min").arg(minutes / 60).arg(minutes % 60);
}

QString Battery::formatTemperature(const Reading &reading)
{
    if (!reading.hasTemperature)
        return QString();
    const QString level = reading.temperature >= kHotCelsius ? QStringLiteral("Alta")
        : reading.temperature <= kColdCelsius ? QStringLiteral("Baja") : QStringLiteral("Normal");
    return QStringLiteral("%1 °C · %2").arg(reading.temperature).arg(level);
}

int Battery::healthOf(long chargeFullUah)
{
    return chargeFullUah > 0 ? int(qMin(100L, (chargeFullUah / 1000 * 100 + kNominalUah / 2000) / (kNominalUah / 1000))) : -1;
}

Battery::Presentation Battery::present(PowerState power, State fallback, int level,
                                       int minutesToFull, bool cold)
{
    // Canvas "Sistema de diseño", artboard Textos (user, 2026-12-31): the words
    // of any phone. The summary is short: the quick panel's tile leaves ~135 px,
    // about 21 characters of Inter 13 px. The detail has the whole line.
    const bool low = level >= 0 && level <= kLowLevel;
    if (power == ChargingFast || power == ChargingSlow) {
        const bool slow = power == ChargingSlow;
        const QString name = slow ? QStringLiteral("Cargando lentamente") : QStringLiteral("Cargando");
        const QString almost = QStringLiteral("Casi completa");
        QString summary = name;
        QString detail = name;
        if (minutesToFull >= 0 && (level >= 99 || minutesToFull < 1)) {
            summary = almost;
            detail += QStringLiteral(" · ") + almost;
        } else if (minutesToFull >= 0) {
            const QString time = duration(minutesToFull);
            if (!slow)
                summary += QStringLiteral(" · ") + time;
            detail += QStringLiteral(" · Completa en ") + time;
        }
        return {QStringLiteral("bolt"), QStringLiteral("battery"), summary, false, detail,
                slow ? QStringLiteral("Con un cargador de pared de 2 A carga más rápido.") : QString()};
    }
    const auto plain = [](const char *barIcon, const char *tileIcon, const QString &text, bool alarm = false,
                          const QString &advice = QString()) {
        return Presentation{QString::fromLatin1(barIcon), QString::fromLatin1(tileIcon), text, alarm, text, advice};
    };
    switch (power) {
    case ChargingFast:
    case ChargingSlow:
        break; // above
    case DrainingOnCable:
        return plain("alert", "battery-alert", QStringLiteral("No está cargando"), true,
                     QStringLiteral("El cargador no alcanza. Probá con otro cargador u otro cable."));
    case Full:
        return plain("plug", "battery-full", QStringLiteral("Completa"));
    case PausedTemp:
        return plain("thermometer", "battery-thermo", QStringLiteral("Carga en pausa"), false,
                     cold ? QStringLiteral("La batería está muy fría. La carga sigue sola cuando tome temperatura.")
                          : QStringLiteral("La batería está muy caliente. La carga sigue sola cuando se enfríe."));
    case Unplugged:
        break;
    case NotManaged:
        // Without the charge manager: only the sign of the current.
        if (fallback == Charging)
            return plain("bolt", "battery", QStringLiteral("Cargando"));
        if (fallback == Idle && !low)
            return plain("", "battery-level", QStringLiteral("Enchufada"));
        break;
    }
    if (low)
        return plain("", "battery-level", QStringLiteral("Batería baja"), true,
                     QStringLiteral("Conectá el cargador. La tablet se apaga sola si baja demasiado."));
    return plain("", "battery-level", QStringLiteral("Usando batería"));
}
