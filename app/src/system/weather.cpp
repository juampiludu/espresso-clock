// SPDX-License-Identifier: MIT
#include "weather.h"

#include "timeformat.h"
#include "weatherfetcher.h"

#include <QFile>
#include <QFileInfo>
#include <QtGlobal>
#include <cmath>

namespace {
constexpr int kTickMs = 60 * 1000;
constexpr qint64 kStaleSecs = 60 * 60;
constexpr int kForecastDays = 6;
constexpr int kHourlySlots = 12;
// A cache farther than this from the configured place is from another place.
constexpr double kSamePlaceDegrees = 0.1;

// Mendiolaza, Córdoba, Argentina (Open-Meteo geocoding).
constexpr double kDefaultLatitude = -31.2641;
constexpr double kDefaultLongitude = -64.3091;

double envDouble(const char *name, double fallback)
{
    bool ok = false;
    const double value = qEnvironmentVariable(name).toDouble(&ok);
    return ok ? value : fallback;
}
} // namespace

Weather::Weather(QObject *parent)
    : QObject(parent),
      m_place(qEnvironmentVariable("ESPRESSO_WEATHER_PLACE", QStringLiteral("Mendiolaza"))),
      m_path(qEnvironmentVariable("ESPRESSO_WEATHER_FILE",
                                  QStringLiteral("/var/cache/espresso-clock/weather.json"))),
      m_fixedNow(QDateTime::fromString(qEnvironmentVariable("ESPRESSO_FIXED_TIME"), Qt::ISODate))
{
    loadCache();

    const QString url = qEnvironmentVariable("ESPRESSO_WEATHER_URL",
                                             QStringLiteral("https://api.open-meteo.com/v1/forecast"));
    if (url != QLatin1String("off")) {
        WeatherFetcher::Config config;
        config.endpoint = QUrl(url);
        config.latitude = envDouble("ESPRESSO_WEATHER_LAT", kDefaultLatitude);
        config.longitude = envDouble("ESPRESSO_WEATHER_LON", kDefaultLongitude);
        config.cachePath = m_path;
        m_fetcher = new WeatherFetcher(config, this);
        connect(m_fetcher, &WeatherFetcher::fetched, this,
                [this](const OpenMeteo::Forecast &forecast, const QDateTime &at) {
                    m_forecast = forecast;
                    m_fetchedAt = at;
                    updateView();
                    emit refreshed(true);
                });
        connect(m_fetcher, &WeatherFetcher::failed, this, [this] { emit refreshed(false); });
        // The place changed since the cache was written: fetch at once.
        const bool samePlace = qAbs(m_forecast.latitude - config.latitude) < kSamePlaceDegrees
            && qAbs(m_forecast.longitude - config.longitude) < kSamePlaceDegrees;
        m_fetcher->start(m_forecast.valid && samePlace ? m_fetchedAt : QDateTime());
    }

    m_tick.setInterval(kTickMs);
    connect(&m_tick, &QTimer::timeout, this, &Weather::updateView);
    if (!m_fixedNow.isValid())
        m_tick.start();
    updateView();
}

Weather::~Weather() = default;

void Weather::setOnline(bool online)
{
    if (online == m_online)
        return;
    m_online = online;
    if (m_fetcher)
        m_fetcher->setOnline(online);
    emit onlineChanged();
    if (stale())
        emit changed(); // staleLabel depends on it

}

QString Weather::region() const
{
    // Only the default place's is known; the city search (4.8) brings the rest.
    return m_place == QLatin1String("Mendiolaza") ? QStringLiteral("Córdoba, Argentina") : QString();
}

void Weather::setHour24(bool hour24)
{
    if (hour24 == m_hour24)
        return;
    m_hour24 = hour24;
    emit hour24Changed();
    updateView();
}

void Weather::refresh()
{
    if (m_fetcher) {
        m_fetcher->fetchNow();
        return;
    }
    loadCache();
    updateView();
    emit refreshed(m_forecast.valid);
}

QDateTime Weather::now() const
{
    return m_fixedNow.isValid() ? m_fixedNow : QDateTime::currentDateTime();
}

void Weather::loadCache()
{
    QFile file(m_path);
    if (!file.open(QIODevice::ReadOnly))
        return; // keep whatever we had
    const OpenMeteo::Forecast forecast = OpenMeteo::parse(file.readAll());
    if (!forecast.valid)
        return;
    m_forecast = forecast;
    // Written right after each fetch, so its mtime is the fetch time.
    m_fetchedAt = QFileInfo(file).lastModified();
}

void Weather::updateView()
{
    QVariantMap next = buildView(m_forecast, m_fetchedAt, now(), m_hour24);
    if (next == m_view)
        return; // nothing visible changed: no signal, no redraw
    m_view = std::move(next);
    emit changed();
}

QVariantMap Weather::buildView(const OpenMeteo::Forecast &f, const QDateTime &fetchedAt,
                               const QDateTime &now, bool hour24)
{
    using namespace OpenMeteo;
    QVariantMap v;
    v.insert(QStringLiteral("updated"), fetchedAt);
    const QDate today = localDate(f, now);
    const int first = dayIndex(f, today);
    if (!covers(f, now) || first < 0) {
        v.insert(QStringLiteral("available"), false);
        return v;
    }

    const Conditions c = conditionsAt(f, now);
    const Condition described = describe(c.code, c.isDay);
    const Day &day = f.days.at(first);
    v.insert(QStringLiteral("available"), true);
    v.insert(QStringLiteral("temperature"), qRound(c.temperature));
    v.insert(QStringLiteral("feelsLike"), qRound(c.feelsLike));
    v.insert(QStringLiteral("condition"), described.label);
    v.insert(QStringLiteral("icon"), described.icon);
    v.insert(QStringLiteral("high"), qRound(day.high));
    v.insert(QStringLiteral("low"), qRound(day.low));
    v.insert(QStringLiteral("humidity"), qRound(c.humidity));
    v.insert(QStringLiteral("dewPoint"), qRound(c.dewPoint));
    v.insert(QStringLiteral("windSpeed"), qRound(c.windSpeed));
    v.insert(QStringLiteral("windFrom"), windLabel(c.windDirection, c.windSpeed));
    v.insert(QStringLiteral("uvIndex"), qRound(day.uvMax));
    v.insert(QStringLiteral("uvLabel"), uvLevel(day.uvMax));
    v.insert(QStringLiteral("sunrise"), TimeFormat::clock(day.sunrise.time(), hour24));
    v.insert(QStringLiteral("sunset"), TimeFormat::clock(day.sunset.time(), hour24));
    v.insert(QStringLiteral("rain"), formatRain(rainNext24h(f, now)));
    v.insert(QStringLiteral("pressure"), qRound(c.pressure));
    v.insert(QStringLiteral("pressureTrend"), trendLabel(pressureChange3h(f, now)));

    QVariantList days;
    for (int i = first; i < f.days.size() && days.size() < kForecastDays; ++i) {
        const Day &d = f.days.at(i);
        days.append(QVariantMap{
            {QStringLiteral("label"), dayLabel(d.date, today)},
            {QStringLiteral("icon"), describe(d.code, true).icon},
            {QStringLiteral("high"), qRound(d.high)},
            {QStringLiteral("low"), qRound(d.low)},
            {QStringLiteral("rainChance"), d.rainChance},
        });
    }
    v.insert(QStringLiteral("forecast"), days);

    QVariantList hours;
    for (const Hour &h : hoursAfter(f, now, kHourlySlots)) {
        hours.append(QVariantMap{
            {QStringLiteral("label"), TimeFormat::hour(h.time.time(), hour24)},
            {QStringLiteral("icon"), describe(h.code, h.isDay).icon},
            {QStringLiteral("temperature"), qRound(h.temperature)},
            {QStringLiteral("rainChance"), h.rainChance},
        });
    }
    v.insert(QStringLiteral("hourly"), hours);

    // A fetch time in the future (the clock jumped back) counts as fresh.
    const qint64 age = fetchedAt.isValid() ? fetchedAt.secsTo(now) : -1;
    const bool stale = !fetchedAt.isValid() || age > kStaleSecs;
    v.insert(QStringLiteral("stale"), stale);
    v.insert(QStringLiteral("age"), stale && age >= 0 ? ageLabel(age) : QString());
    return v;
}

Weather::Condition Weather::describe(int code, bool isDay)
{
    // WMO weather interpretation codes, as used by Open-Meteo.
    const QString clearIcon = isDay ? QStringLiteral("sun") : QStringLiteral("moon");
    const QString partlyIcon = isDay ? QStringLiteral("weather") : QStringLiteral("moon");
    switch (code) {
    case 0: return {QStringLiteral("Despejado"), clearIcon};
    case 1: return {QStringLiteral("Mayormente despejado"), partlyIcon};
    case 2: return {QStringLiteral("Parcialmente nublado"), partlyIcon};
    case 3: return {QStringLiteral("Nublado"), QStringLiteral("cloud")};
    case 45: case 48: return {QStringLiteral("Niebla"), QStringLiteral("fog")};
    case 51: case 53: case 55: return {QStringLiteral("Llovizna"), QStringLiteral("rain")};
    case 56: case 57: return {QStringLiteral("Llovizna helada"), QStringLiteral("rain")};
    case 61: return {QStringLiteral("Lluvia débil"), QStringLiteral("rain")};
    case 63: return {QStringLiteral("Lluvia"), QStringLiteral("rain")};
    case 65: return {QStringLiteral("Lluvia fuerte"), QStringLiteral("rain")};
    case 66: case 67: return {QStringLiteral("Lluvia helada"), QStringLiteral("rain")};
    case 71: case 73: case 75: case 77: return {QStringLiteral("Nieve"), QStringLiteral("snow")};
    case 80: case 81: case 82: return {QStringLiteral("Chaparrones"), QStringLiteral("rain")};
    case 85: case 86: return {QStringLiteral("Nevadas"), QStringLiteral("snow")};
    case 95: return {QStringLiteral("Tormenta"), QStringLiteral("storm")};
    case 96: case 99: return {QStringLiteral("Tormenta con granizo"), QStringLiteral("storm")};
    default: return {QStringLiteral("Sin datos"), QStringLiteral("cloud")};
    }
}

QString Weather::dayLabel(const QDate &date, const QDate &today)
{
    if (date == today)
        return QStringLiteral("Hoy");
    // QDate::dayOfWeek(): 1 = Monday ... 7 = Sunday.
    static const char *const kNames[] = {"Lun", "Mar", "Mié", "Jue", "Vie", "Sáb", "Dom"};
    return QString::fromUtf8(kNames[date.dayOfWeek() - 1]);
}

QString Weather::windLabel(double degrees, double speed)
{
    if (speed < 2)
        return QStringLiteral("Calma");
    // Eight sectors of 45°, centered on north, northeast, ...
    static const char *const kFrom[] = {"Del norte", "Del noreste", "Del este", "Del sureste",
                                        "Del sur", "Del suroeste", "Del oeste", "Del noroeste"};
    const int sector = int(std::lround(std::fmod(std::fmod(degrees, 360) + 360, 360) / 45)) % 8;
    return QString::fromUtf8(kFrom[sector]);
}

QString Weather::uvLevel(double index)
{
    // World Health Organization categories, on the rounded index.
    const long uv = std::lround(index);
    if (uv <= 2) return QStringLiteral("Bajo");
    if (uv <= 5) return QStringLiteral("Moderado");
    if (uv <= 7) return QStringLiteral("Alto");
    if (uv <= 10) return QStringLiteral("Muy alto");
    return QStringLiteral("Extremo");
}

QString Weather::trendLabel(std::optional<double> change3h)
{
    // Forecasters call a change of 1 hPa or more in three hours a trend.
    if (!change3h)
        return QString();
    if (*change3h >= 1.0) return QStringLiteral("Subiendo");
    if (*change3h <= -1.0) return QStringLiteral("Bajando");
    return QStringLiteral("Estable");
}

QString Weather::ageLabel(qint64 seconds)
{
    const qint64 minutes = qMax<qint64>(1, seconds / 60);
    if (minutes < 60)
        return QStringLiteral("hace %1 min").arg(minutes);
    const qint64 hours = minutes / 60;
    if (hours < 48)
        return QStringLiteral("hace %1 h").arg(hours);
    return QStringLiteral("hace %1 días").arg(hours / 24);
}

QString Weather::formatRain(double mm)
{
    // Spanish decimal comma; one decimal below 10 mm, where it matters.
    const double tenths = std::round(mm * 10) / 10;
    if (tenths >= 10 || tenths == std::floor(tenths))
        return QStringLiteral("%1 mm").arg(qRound(tenths));
    return QStringLiteral("%1 mm").arg(QString::number(tenths, 'f', 1).replace(u'.', u','));
}

QString Weather::staleLabel(bool online, const QString &age)
{
    const QString what = online ? QStringLiteral("Sin actualizar") : QStringLiteral("Sin conexión");
    return age.isEmpty() ? what : what + QStringLiteral(" · ") + age;
}
