// SPDX-License-Identifier: MIT
// Unit tests for the pure logic of EspressoClock.System.
#include "backlight.h"
#include "battery.h"
#include "clock.h"
#include "colorscience.h"
#include "network.h"
#include "orientation.h"
#include "photos.h"
#include "photostore.h"
#include "powerbutton.h"
#include "preferences.h"
#include "slideshow.h"
#include "systeminfo.h"
#include "timeformat.h"
#include "openmeteo.h"
#include "wallpaper.h"
#include "weather.h"
#include "weatherfetcher.h"

#include <QBuffer>
#include <QDir>
#include <QFile>
#include <QFileInfo>
#include <QImage>
#include <QJsonDocument>
#include <QJsonObject>
#include <QPainter>
#include <QScopeGuard>
#include <QSignalSpy>
#include <QTcpServer>
#include <QTcpSocket>
#include <QTimeZone>
#include <QUrlQuery>
#include <QTemporaryDir>
#include <QTest>
#include <cstdio>
#include <memory>

#include <fcntl.h>
#include <linux/input.h>
#include <sys/stat.h>
#include <unistd.h>

namespace {
// Writes a sysfs-like attribute file, creating its directories.
void writeAttribute(const QString &root, const QString &relative, const QByteArray &value)
{
    const QString path = root + QLatin1Char('/') + relative;
    QDir().mkpath(QFileInfo(path).path());
    QFile file(path);
    QVERIFY(file.open(QIODevice::WriteOnly));
    file.write(value + '\n');
}
QByteArray sampleJson()
{
    QFile file(QFINDTESTDATA("../dev/open-meteo-sample.json"));
    return file.open(QIODevice::ReadOnly) ? file.readAll() : QByteArray();
}

OpenMeteo::Forecast sample()
{
    return OpenMeteo::parse(sampleJson());
}

// A wall time in Mendiolaza (UTC-3), as the sample's times are.
QDateTime at(const char *iso)
{
    const QDateTime wall = QDateTime::fromString(QLatin1StringView(iso), Qt::ISODate);
    return QDateTime(wall.date(), wall.time(), QTimeZone::fromSecondsAheadOfUtc(-3 * 3600));
}

// A preferences file of its own for one test, through the environment.
struct PreferencesFile {
    QTemporaryDir dir;
    // In a folder that does not exist yet, as on the first run.
    QString path = dir.filePath("state/preferences.json");

    PreferencesFile() { qputenv("ESPRESSO_PREFERENCES", QFile::encodeName(path)); }
    ~PreferencesFile() { qunsetenv("ESPRESSO_PREFERENCES"); }
    void write(const QByteArray &contents) const
    {
        QDir().mkpath(QFileInfo(path).path());
        QFile file(path);
        QVERIFY(file.open(QIODevice::WriteOnly));
        file.write(contents);
    }
    QJsonObject json() const
    {
        QFile file(path);
        return file.open(QIODevice::ReadOnly) ? QJsonDocument::fromJson(file.readAll()).object() : QJsonObject();
    }
};

// Answers every HTTP request with 'status' and 'body', then closes.
class FakeServer : public QTcpServer
{
public:
    int status = 200;
    QByteArray body;
    QByteArray lastRequest;

protected:
    void incomingConnection(qintptr handle) override
    {
        auto *socket = new QTcpSocket(this);
        socket->setSocketDescriptor(handle);
        auto buffer = std::make_shared<QByteArray>();
        connect(socket, &QTcpSocket::readyRead, socket, [this, socket, buffer] {
            *buffer += socket->readAll();
            if (!buffer->contains("\r\n\r\n"))
                return;
            lastRequest = *buffer;
            buffer->clear();
            socket->write("HTTP/1.1 " + QByteArray::number(status) + " X\r\nContent-Type: "
                          "application/json\r\nConnection: close\r\nContent-Length: "
                          + QByteArray::number(body.size()) + "\r\n\r\n" + body);
            socket->disconnectFromHost();
        });
        connect(socket, &QTcpSocket::disconnected, socket, &QObject::deleteLater);
    }
};
} // namespace

class TestSystem : public QObject
{
    Q_OBJECT

private slots:
    // OKLCH reference values from the spec's own converter.
    void oklchRoundTrip()
    {
        const ColorScience::Oklch white = ColorScience::toOklch(Qt::white);
        QVERIFY(qAbs(white.L - 1.0) < 1e-3);
        QVERIFY(white.C < 1e-3);
        const ColorScience::Oklch red = ColorScience::toOklch(QColor(255, 0, 0));
        QVERIFY(qAbs(red.L - 0.628) < 2e-3);
        QVERIFY(qAbs(red.C - 0.258) < 2e-3);
        QVERIFY(qAbs(red.h - 29.2) < 0.5);
        for (const char *hex : {"#3c5a8c", "#a8d391", "#fcaf91", "#808080"}) {
            const QColor color = QColor::fromString(QLatin1StringView(hex));
            const QColor back = ColorScience::fromOklch(ColorScience::toOklch(color));
            QVERIFY2(qAbs(back.red() - color.red()) <= 1 && qAbs(back.green() - color.green()) <= 1
                         && qAbs(back.blue() - color.blue()) <= 1,
                     hex);
        }
    }

    void wcagContrast()
    {
        QVERIFY(qAbs(ColorScience::contrast(Qt::white, Qt::black) - 21.0) < 1e-6);
        QVERIFY(qAbs(ColorScience::contrast(Qt::gray, Qt::gray) - 1.0) < 1e-9);
        QCOMPARE(ColorScience::hueDistance(350, 10), 20.0);
        QCOMPARE(ColorScience::hueDistance(10, 190), 180.0);
    }

    void dominantColorFollowsTheVividArea()
    {
        // Mostly grey sky with a smaller red area: the red wins.
        QImage image(200, 100, QImage::Format_RGB32);
        image.fill(QColor(120, 125, 130));
        QPainter(&image).fillRect(0, 60, 200, 40, QColor(200, 40, 30));
        const QColor dominant = ColorScience::dominantColor(image);
        QVERIFY(dominant.isValid());
        QVERIFY(ColorScience::hueDistance(ColorScience::toOklch(dominant).h,
                                          ColorScience::toOklch(QColor(200, 40, 30)).h) < 10);
    }

    void dominantColorOfAGreyImageIsInvalid()
    {
        QImage image(64, 64, QImage::Format_RGB32);
        image.fill(QColor(90, 90, 92));
        QVERIFY(!ColorScience::dominantColor(image).isValid());
        QVERIFY(!ColorScience::dominantColor(QImage()).isValid());
    }

    void msUntilNextMinute_data()
    {
        QTest::addColumn<QTime>("time");
        QTest::addColumn<int>("expected");
        QTest::newRow("on the boundary") << QTime(12, 0, 0, 0) << 60000;
        QTest::newRow("mid minute") << QTime(12, 0, 30, 250) << 29750;
        QTest::newRow("last ms") << QTime(23, 59, 59, 999) << 1;
    }
    void msUntilNextMinute()
    {
        QFETCH(QTime, time);
        QFETCH(int, expected);
        QCOMPARE(Clock::msUntilNextMinute(time), expected);
    }

    void formatDate()
    {
        QCOMPARE(Clock::formatDate(QDate(2026, 12, 18)), QStringLiteral("Viernes, 18 de diciembre"));
        QCOMPARE(Clock::formatDate(QDate(2027, 1, 4)), QStringLiteral("Lunes, 4 de enero"));
    }

    // Every way the UI writes a time, at the hours that go wrong.
    void timeFormats_data()
    {
        QTest::addColumn<QTime>("time");
        QTest::addColumn<QString>("clock");
        QTest::addColumn<QString>("label");
        QTest::addColumn<QString>("hour");
        QTest::addColumn<QString>("article");
        QTest::newRow("00:05") << QTime(0, 5) << "12:05" << "12:05 a. m." << "12 am" << "las 12:05 a. m.";
        QTest::newRow("01:30") << QTime(1, 30) << "1:30" << "1:30 a. m." << "1 am" << "la 1:30 a. m.";
        QTest::newRow("11:59") << QTime(11, 59) << "11:59" << "11:59 a. m." << "11 am" << "las 11:59 a. m.";
        QTest::newRow("12:00") << QTime(12, 0) << "12:00" << "12:00 p. m." << "12 pm" << "las 12:00 p. m.";
        QTest::newRow("12:59") << QTime(12, 59) << "12:59" << "12:59 p. m." << "12 pm" << "las 12:59 p. m.";
        QTest::newRow("13:07") << QTime(13, 7) << "1:07" << "1:07 p. m." << "1 pm" << "la 1:07 p. m.";
        QTest::newRow("23:59") << QTime(23, 59) << "11:59" << "11:59 p. m." << "11 pm" << "las 11:59 p. m.";
    }
    void timeFormats()
    {
        QFETCH(QTime, time);
        const auto spaces = [](QString text) { return text.replace(QChar(0xA0), u' '); };
        QTEST(TimeFormat::clock(time, false), "clock");
        QTEST(spaces(TimeFormat::label(time, false)), "label");
        QTEST(TimeFormat::hour(time, false), "hour");
        QTEST(spaces(TimeFormat::withArticle(time, false)), "article");
        // The 24-hour format is the plain one, everywhere.
        const QString plain = time.toString("HH:mm");
        QCOMPARE(TimeFormat::clock(time, true), plain);
        QCOMPARE(TimeFormat::label(time, true), plain);
        QCOMPARE(TimeFormat::hour(time, true), time.toString("HH"));
        QCOMPARE(TimeFormat::withArticle(time, true), (time.hour() == 1 ? "la " : "las ") + plain);
    }

    void clockFollowsTheFormat()
    {
        qputenv("ESPRESSO_FIXED_TIME", "2026-12-31T21:07");
        Clock clock;
        qunsetenv("ESPRESSO_FIXED_TIME");
        QCOMPARE(clock.time(), "21:07");
        QSignalSpy changed(&clock, &Clock::timeChanged);
        clock.setHour24(false);
        QCOMPARE(clock.time(), "9:07"); // never a. m. or p. m. on the clock itself
        QCOMPARE(changed.count(), 1);
    }

    void zoneNames()
    {
        if (!QTimeZone::isTimeZoneIdAvailable("Asia/Kolkata"))
            QSKIP("no time zone database here");
        const QDateTime at(QDate(2026, 12, 31), QTime(12, 0), QTimeZone::UTC);
        const auto name = [&](const char *id) { return Clock::formatZone(QTimeZone(id), at); };
        QCOMPARE(name("America/Argentina/Cordoba"), "Argentina (GMT−3)");
        QCOMPARE(name("Asia/Kolkata"), "Kolkata (GMT+5:30)"); // no Spanish locale there
        QCOMPARE(name("UTC"), "UTC (GMT)");
    }

    // The power button: a pipe stands in for the kernel's input device.
    void powerButton()
    {
        QTemporaryDir dir;
        const QByteArray path = QFile::encodeName(dir.filePath("keys"));
        QCOMPARE(::mkfifo(path.constData(), 0600), 0);
        const int writer = ::open(path.constData(), O_RDWR | O_CLOEXEC);
        QVERIFY(writer >= 0);
        const auto key = [&](int code, int value) {
            input_event event{};
            event.type = EV_KEY;
            event.code = quint16(code);
            event.value = value;
            QCOMPARE(::write(writer, &event, sizeof event), ssize_t(sizeof event));
        };
        qputenv("ESPRESSO_POWER_KEY", path);
        PowerButton button;
        qunsetenv("ESPRESSO_POWER_KEY");
        QVERIFY(button.available());
        QSignalSpy shortPress(&button, &PowerButton::shortPressed);
        QSignalSpy longPress(&button, &PowerButton::longPressed);

        key(KEY_VOLUMEUP, 1);
        key(KEY_VOLUMEUP, 0);
        key(KEY_POWER, 1);
        QTest::qWait(100);
        QCOMPARE(shortPress.count(), 0); // not yet: it could become a long one
        key(KEY_POWER, 0);
        QTRY_COMPARE(shortPress.count(), 1);
        QCOMPARE(longPress.count(), 0);

        key(KEY_POWER, 1);
        QTRY_COMPARE(longPress.count(), 1); // with the finger still down
        key(KEY_POWER, 2);
        key(KEY_POWER, 0);
        QTest::qWait(100);
        QCOMPARE(shortPress.count(), 1);
        ::close(writer);
    }

    void withoutAPowerButton()
    {
        qputenv("ESPRESSO_POWER_KEY", "/nonexistent");
        QVERIFY(!PowerButton().available());
        qunsetenv("ESPRESSO_POWER_KEY");
    }

    void savedNetworks()
    {
        Network::Snapshot s;
        s.connected = true;
        s.ssid = "Casa";
        s.savedNames = {"Trabajo", "Celular", "Casa", "Bar"};
        s.inRange = {"Casa", "Trabajo", "Vecino"};
        QStringList shown;
        for (const QVariant &row : Network::savedList(s))
            shown.append(row.toMap()["name"].toString() + ": " + row.toMap()["status"].toString());
        QCOMPARE(shown, QStringList({"Casa: Conectada", "Trabajo: Al alcance", "Bar: No está al alcance",
                                     "Celular: No está al alcance"}));
        s.connected = false; // the last name must not look connected
        QVERIFY(!Network::savedList(s).constFirst().toMap()["connected"].toBool());
        QCOMPARE(Network::qualityFor(90), "Señal muy buena");
        QCOMPARE(Network::qualityFor(10), "Señal débil");
        QCOMPARE(Network::qualityFor(0), "");
    }

    void photosSummary()
    {
        QCOMPARE(Photos::summaryFor(0, 0, 30), "Todavía no hay fotos");
        QCOMPARE(Photos::summaryFor(24, 20, 30), "24 fotos · Cambia cada 30 min");
        QCOMPARE(Photos::summaryFor(24, 20, 60), "24 fotos · Cambia cada hora");
        QCOMPARE(Photos::summaryFor(24, 20, 0), "24 fotos · No cambia sola");
        QCOMPARE(Photos::summaryFor(1, 1, 30), "1 foto · No cambia sola");
    }

    void classify_data()
    {
        QTest::addColumn<bool>("valid");
        QTest::addColumn<long>("currentUa");
        QTest::addColumn<int>("expected");
        QTest::newRow("no battery") << false << 0L << int(Battery::Unknown);
        QTest::newRow("charging") << true << 310000L << int(Battery::Charging);
        QTest::newRow("discharging") << true << -240000L << int(Battery::Discharging);
        QTest::newRow("idle band") << true << 15000L << int(Battery::Idle);
        QTest::newRow("band edge") << true << -20000L << int(Battery::Idle);
    }
    void classify()
    {
        QFETCH(bool, valid);
        QFETCH(long, currentUa);
        QFETCH(int, expected);
        Battery::Reading reading;
        reading.valid = valid;
        reading.level = valid ? 50 : -1;
        reading.currentUa = currentUa;
        QCOMPARE(int(Battery::classify(reading)), expected);
    }

    void readPicksTheBattery()
    {
        QTemporaryDir root;
        QVERIFY(root.isValid());
        // A charger entry first, which must be skipped.
        writeAttribute(root.path(), "class/power_supply/ac/type", "Mains");
        writeAttribute(root.path(), "class/power_supply/max170xx_battery/type", "Battery");
        writeAttribute(root.path(), "class/power_supply/max170xx_battery/capacity", "86");
        writeAttribute(root.path(), "class/power_supply/max170xx_battery/current_avg", "-240000");
        writeAttribute(root.path(), "class/power_supply/max170xx_battery/current_now", "-999999");

        const Battery::Reading reading = Battery::read(root.path());
        QVERIFY(reading.valid);
        QCOMPARE(reading.level, 86);
        QCOMPARE(reading.currentUa, -240000L); // current_avg wins over current_now
    }

    void readFallsBackToCurrentNow()
    {
        QTemporaryDir root;
        writeAttribute(root.path(), "class/power_supply/bat/type", "Battery");
        writeAttribute(root.path(), "class/power_supply/bat/capacity", "15");
        writeAttribute(root.path(), "class/power_supply/bat/current_now", "120000");
        const Battery::Reading reading = Battery::read(root.path());
        QCOMPARE(reading.level, 15);
        QCOMPARE(reading.currentUa, 120000L);
    }

    void parseChargedState()
    {
        // format_status of espresso-charged, as on the tablet.
        const Battery::Managed m = Battery::parseState(
            "state=draining_on_cable\ncable=ac\nmode=hc\nweak=0\ncharging=on\n"
            "capacity=41\ncurrent_ma=-212\nminutes_to_full=-1\ndischarge_notice=3\n");
        QVERIFY(m.valid);
        QCOMPARE(m.minutesToFull, -1);
        QCOMPARE(Battery::parseState("state=charging_fast\nminutes_to_full=35\n").minutesToFull, 35);
        QCOMPARE(Battery::parseState("state=charging_fast\nminutes_to_full=x\n").minutesToFull, -1);
        QCOMPARE(int(m.power), int(Battery::DrainingOnCable));
        QCOMPARE(m.dischargeNotice, 3L);
        QCOMPARE(int(Battery::parseState("state=full\n").power), int(Battery::Full));
        QCOMPARE(int(Battery::parseState("state=charging_slow").power), int(Battery::ChargingSlow));
        // Unknown words and garbage: as without the service.
        QVERIFY(!Battery::parseState("state=warp_speed\ndischarge_notice=2\n").valid);
        QCOMPARE(Battery::parseState("state=warp_speed\ndischarge_notice=2\n").dischargeNotice, 0L);
        QVERIFY(!Battery::parseState("").valid);
        QVERIFY(!Battery::parseState("cable=ac\n").valid);
    }

    void presentation_data()
    {
        QTest::addColumn<int>("power");
        QTest::addColumn<int>("fallback");
        QTest::addColumn<int>("level");
        QTest::addColumn<int>("minutes");
        QTest::addColumn<QString>("barIcon");
        QTest::addColumn<QString>("tileIcon");
        QTest::addColumn<QString>("summary");
        QTest::addColumn<bool>("alarm");
        const int any = Battery::Idle;
        QTest::newRow("unplugged") << int(Battery::Unplugged) << any << 62 << -1 << "" << "battery-level"
                                   << "Usando batería" << false;
        QTest::newRow("unplugged low") << int(Battery::Unplugged) << any << 15 << -1 << "" << "battery-level"
                                       << "Batería baja" << true;
        QTest::newRow("fast") << int(Battery::ChargingFast) << any << 67 << -1 << "bolt" << "battery"
                              << "Cargando" << false;
        QTest::newRow("slow, low") << int(Battery::ChargingSlow) << any << 10 << -1 << "bolt" << "battery"
                                   << "Cargando lentamente" << false;
        QTest::newRow("draining") << int(Battery::DrainingOnCable) << any << 41 << -1 << "alert"
                                  << "battery-alert" << "No está cargando" << true;
        QTest::newRow("full") << int(Battery::Full) << any << 98 << -1 << "plug" << "battery-full"
                              << "Completa" << false;
        QTest::newRow("temp") << int(Battery::PausedTemp) << any << 58 << -1 << "thermometer"
                              << "battery-thermo" << "Carga en pausa" << false;
        // The time to full, only while charging.
        QTest::newRow("fast, 35 min") << int(Battery::ChargingFast) << any << 70 << 35 << "bolt" << "battery"
                                      << "Cargando · 35 min" << false;
        QTest::newRow("fast, 68 min") << int(Battery::ChargingFast) << any << 40 << 68 << "bolt" << "battery"
                                      << "Cargando · 1 h 10 min" << false;
        QTest::newRow("slow, 5 h 19") << int(Battery::ChargingSlow) << any << 20 << 319 << "bolt" << "battery"
                                      << "Cargando lentamente" << false;
        QTest::newRow("fast, 179 min") << int(Battery::ChargingFast) << any << 20 << 179 << "bolt" << "battery"
                                       << "Cargando · 3 h" << false;
        QTest::newRow("fast, almost") << int(Battery::ChargingFast) << any << 99 << 3 << "bolt" << "battery"
                                      << "Casi completa" << false;
        QTest::newRow("slow, almost") << int(Battery::ChargingSlow) << any << 90 << 0 << "bolt" << "battery"
                                      << "Casi completa" << false;
        QTest::newRow("draining ignores minutes") << int(Battery::DrainingOnCable) << any << 41 << 30 << "alert"
                                                  << "battery-alert" << "No está cargando" << true;
        QTest::newRow("full ignores minutes") << int(Battery::Full) << any << 100 << 30 << "plug"
                                              << "battery-full" << "Completa" << false;
        // Without espresso-charged: the sign of the current, as before.
        QTest::newRow("no service, charging") << int(Battery::NotManaged) << int(Battery::Charging) << 50 << -1
                                              << "bolt" << "battery" << "Cargando" << false;
        QTest::newRow("no service, idle") << int(Battery::NotManaged) << int(Battery::Idle) << 50 << -1 << ""
                                          << "battery-level" << "Enchufada" << false;
        QTest::newRow("no service, draining low") << int(Battery::NotManaged) << int(Battery::Discharging)
                                                  << 12 << -1 << "" << "battery-level" << "Batería baja" << true;
    }
    void presentation()
    {
        QFETCH(int, power);
        QFETCH(int, fallback);
        QFETCH(int, level);
        QFETCH(int, minutes);
        QFETCH(QString, barIcon);
        QFETCH(QString, tileIcon);
        QFETCH(QString, summary);
        QFETCH(bool, alarm);
        const Battery::Presentation p =
            Battery::present(Battery::PowerState(power), Battery::State(fallback), level, minutes);
        QCOMPARE(p.barIcon, barIcon);
        QCOMPARE(p.tileIcon, tileIcon);
        QCOMPARE(p.summary, summary);
        QCOMPARE(p.alarm, alarm);
        // Every summary fits the quick panel tile (about 21 characters).
        QVERIFY(p.summary.size() <= 21);
    }

    // Ajustes has room for the whole line, and says what to do.
    void batteryDetail()
    {
        const auto shown = [](Battery::PowerState power, int level, int minutes, bool cold = false) {
            return Battery::present(power, Battery::Idle, level, minutes, cold);
        };
        QCOMPARE(shown(Battery::ChargingFast, 40, 68).detail, "Cargando · Completa en 1 h 10 min");
        QCOMPARE(shown(Battery::ChargingFast, 40, 68).advice, "");
        QCOMPARE(shown(Battery::ChargingSlow, 20, 319).detail, "Cargando lentamente · Completa en 5 h 20 min");
        QVERIFY(shown(Battery::ChargingSlow, 20, 319).advice.contains("2 A"));
        QCOMPARE(shown(Battery::ChargingFast, 99, 4).detail, "Cargando · Casi completa");
        QCOMPARE(shown(Battery::Unplugged, 62, -1).advice, "");
        QVERIFY(shown(Battery::Unplugged, 12, -1).advice.startsWith("Conectá el cargador"));
        QVERIFY(shown(Battery::DrainingOnCable, 41, -1).advice.startsWith("El cargador no alcanza"));
        QVERIFY(shown(Battery::PausedTemp, 58, -1).advice.contains("caliente"));
        QVERIFY(shown(Battery::PausedTemp, 58, -1, true).advice.contains("fría"));
        QVERIFY(Battery::parseState("state=paused_temp\ncharging=paused-cold\n").cold);
        QVERIFY(!Battery::parseState("state=paused_temp\ncharging=paused-hot\n").cold);
    }

    void batteryGauge()
    {
        QTemporaryDir root;
        const QString bat = "class/power_supply/bat/";
        writeAttribute(root.path(), bat + "type", "Battery");
        writeAttribute(root.path(), bat + "capacity", "82");
        Battery::Reading reading = Battery::read(root.path());
        QCOMPARE(Battery::formatTemperature(reading), ""); // unknown, not 0 °C
        QCOMPARE(reading.cycles, -1);
        QCOMPARE(Battery::healthOf(reading.chargeFullUah), -1);
        writeAttribute(root.path(), bat + "temp", "279");
        writeAttribute(root.path(), bat + "cycle_count", "1424");
        writeAttribute(root.path(), bat + "charge_full", "2950000");
        reading = Battery::read(root.path());
        QCOMPARE(Battery::formatTemperature(reading), "28 °C · Normal");
        QCOMPARE(reading.cycles, 1424);
        QCOMPARE(Battery::healthOf(reading.chargeFullUah), 74); // of 4000 mAh
        QCOMPARE(Battery::healthOf(4200000), 100);
        reading.temperature = 46;
        QCOMPARE(Battery::formatTemperature(reading), "46 °C · Alta");
        reading.temperature = -2;
        QCOMPARE(Battery::formatTemperature(reading), "-2 °C · Baja");
    }

    // The app follows the daemon's file (replaced with a rename, as the
    // daemon does) and raises the notice only when the counter grows.
    void followsTheStateFile()
    {
        QTemporaryDir root;
        writeAttribute(root.path(), "class/power_supply/bat/type", "Battery");
        writeAttribute(root.path(), "class/power_supply/bat/capacity", "84");
        const QString dir = root.path() + "/run";
        QDir().mkpath(dir);
        const auto publish = [&](const QByteArray &text) {
            QFile tmp(dir + "/state.tmp");
            QVERIFY(tmp.open(QIODevice::WriteOnly));
            tmp.write(text);
            tmp.close();
            QVERIFY(::rename(QFile::encodeName(dir + "/state.tmp"), QFile::encodeName(dir + "/state")) == 0);
        };
        publish("state=charging_fast\ndischarge_notice=2\n");
        qputenv("ESPRESSO_SYSFS_ROOT", root.path().toLocal8Bit());
        qputenv("ESPRESSO_CHARGED_STATE", (dir + "/state").toLocal8Bit());
        Battery battery;
        qunsetenv("ESPRESSO_SYSFS_ROOT");
        qunsetenv("ESPRESSO_CHARGED_STATE");
        QCOMPARE(int(battery.powerState()), int(Battery::ChargingFast));
        QCOMPARE(battery.summary(), QStringLiteral("Cargando"));

        QSignalSpy notices(&battery, &Battery::dischargeNoticeRaised);
        publish("state=unplugged\ndischarge_notice=3\n");
        QTRY_COMPARE(int(battery.powerState()), int(Battery::Unplugged));
        QCOMPARE(notices.count(), 1); // 2 at start was only the baseline
        QCOMPARE(battery.barIcon(), QString());

        publish("state=draining_on_cable\ndischarge_notice=3\n");
        QTRY_COMPARE(int(battery.powerState()), int(Battery::DrainingOnCable));
        QCOMPARE(notices.count(), 1); // same counter: no new notice
        QVERIFY(battery.alarm());

        // The service stops (its directory goes) and comes back from 0.
        QFile::remove(dir + "/state");
        QTRY_COMPARE(int(battery.powerState()), int(Battery::NotManaged));
        publish("state=charging_slow\ndischarge_notice=0\n");
        QTRY_COMPARE(int(battery.powerState()), int(Battery::ChargingSlow));
        publish("state=unplugged\ndischarge_notice=1\n");
        QTRY_COMPARE(notices.count(), 2);
    }

    void readWithoutBattery()
    {
        QTemporaryDir root;
        writeAttribute(root.path(), "class/power_supply/ac/type", "Mains");
        QVERIFY(!Battery::read(root.path()).valid);
        QVERIFY(!Battery::read(root.path() + "/does-not-exist").valid);
    }
    // A real Open-Meteo response for Mendiolaza, saved in app/dev
    // (fetched 2026-12-19 at 12:05, UTC-3), with exactly the fields
    // OpenMeteo::requestUrl asks for.
    void parseOpenMeteo()
    {
        const OpenMeteo::Forecast f = sample();
        QVERIFY(f.valid);
        QCOMPARE(f.utcOffset, -3 * 3600);
        QCOMPARE(f.current.time, at("2026-12-19T12:00"));
        QCOMPARE(f.current.time, QDateTime(QDate(2026, 12, 19), QTime(15, 0), QTimeZone::UTC));
        QCOMPARE(f.current.temperature, 26.6);
        QCOMPARE(f.current.feelsLike, 28.8);
        QCOMPARE(f.current.code, 3);
        QVERIFY(f.current.isDay);
        QCOMPARE(f.current.humidity, 53.0);
        QCOMPARE(f.current.dewPoint, 16.3);
        QCOMPARE(f.current.windSpeed, 10.9);
        QCOMPARE(f.current.windDirection, 68.0);
        QCOMPARE(f.current.pressure, 1010.8);
        // 3 past hours plus 168 ahead.
        QCOMPARE(f.hours.size(), 171);
        QCOMPARE(f.hours.first().time, at("2026-12-19T09:00"));
        QCOMPARE(f.hours.last().time, at("2026-12-26T11:00"));
        QCOMPARE(f.days.size(), 7);
        const OpenMeteo::Day &today = f.days.first();
        QCOMPARE(today.date, QDate(2026, 12, 19));
        QCOMPARE(today.code, 3);
        QCOMPARE(today.high, 27.8);
        QCOMPARE(today.low, 15.9);
        QCOMPARE(today.rainChance, 29);
        QCOMPARE(today.uvMax, 8.55);
        QCOMPARE(today.sunrise, at("2026-12-19T06:08"));
        QCOMPARE(today.sunset, at("2026-12-19T20:19"));
    }

    void parseRejectsGarbage()
    {
        QVERIFY(!OpenMeteo::parse("").valid);
        QVERIFY(!OpenMeteo::parse("not json").valid);
        QVERIFY(!OpenMeteo::parse(R"({"current": {"temperature_2m": 20}})").valid);
    }

    void requestUrlAsksForEverything()
    {
        const QUrl url = OpenMeteo::requestUrl(QUrl("https://api.open-meteo.com/v1/forecast"),
                                               -31.2641, -64.3091);
        const QUrlQuery query(url);
        QCOMPARE(url.path(), QStringLiteral("/v1/forecast"));
        QCOMPARE(query.queryItemValue("latitude"), QStringLiteral("-31.2641"));
        QCOMPARE(query.queryItemValue("longitude"), QStringLiteral("-64.3091"));
        QCOMPARE(query.queryItemValue("forecast_hours"), QStringLiteral("168"));
        QVERIFY(query.queryItemValue("hourly").contains("precipitation_probability"));
        QVERIFY(query.queryItemValue("daily").contains("uv_index_max"));
    }

    // Fresh: the current block. Hours later (offline): the hourly slot.
    void conditionsAt()
    {
        const OpenMeteo::Forecast f = sample();
        QCOMPARE(OpenMeteo::conditionsAt(f, at("2026-12-19T12:20")).feelsLike, 28.8);
        const OpenMeteo::Conditions later = OpenMeteo::conditionsAt(f, at("2026-12-21T12:30"));
        QCOMPARE(later.time, at("2026-12-21T12:00"));
        QCOMPARE(later.pressure, 1006.6);
    }

    void forecastHorizon()
    {
        const OpenMeteo::Forecast f = sample();
        QVERIFY(OpenMeteo::covers(f, at("2026-12-26T11:30")));
        QVERIFY(!OpenMeteo::covers(f, at("2026-12-26T12:30")));
        QCOMPARE(OpenMeteo::dayIndex(f, QDate(2026, 12, 19)), 0);
        QCOMPARE(OpenMeteo::dayIndex(f, QDate(2026, 12, 21)), 2);
        QCOMPARE(OpenMeteo::dayIndex(f, QDate(2027, 1, 1)), -1);
        // 01:30 UTC on the 20th is still the 19th in Mendiolaza.
        QCOMPARE(OpenMeteo::localDate(f, QDateTime(QDate(2026, 12, 20), QTime(1, 30), QTimeZone::UTC)),
                 QDate(2026, 12, 19));
    }

    void hoursRainAndPressure()
    {
        const OpenMeteo::Forecast f = sample();
        const QList<OpenMeteo::Hour> next = OpenMeteo::hoursAfter(f, at("2026-12-19T12:20"), 12);
        QCOMPARE(next.size(), 12);
        QCOMPARE(next.first().time, at("2026-12-19T13:00"));
        QCOMPARE(next.last().time, at("2026-12-20T00:00"));
        QVERIFY(qAbs(OpenMeteo::rainNext24h(f, at("2026-12-21T12:00")) - 3.6) < 1e-6);
        QCOMPARE(OpenMeteo::rainNext24h(f, at("2026-12-19T12:20")), 0.0);
        const std::optional<double> falling = OpenMeteo::pressureChange3h(f, at("2026-12-21T12:00"));
        QVERIFY(falling);
        QVERIFY(qAbs(*falling + 2.6) < 1e-6);
        // 07:00 is before the first slot: no trend.
        QVERIFY(!OpenMeteo::pressureChange3h(f, at("2026-12-19T10:00")));
    }

    void viewWhenFresh()
    {
        const QVariantMap v =
            Weather::buildView(sample(), at("2026-12-19T12:05"), at("2026-12-19T12:20"));
        QCOMPARE(v["available"].toBool(), true);
        QCOMPARE(v["temperature"].toInt(), 27);
        QCOMPARE(v["feelsLike"].toInt(), 29);
        QCOMPARE(v["condition"].toString(), QStringLiteral("Nublado"));
        QCOMPARE(v["high"].toInt(), 28);
        QCOMPARE(v["low"].toInt(), 16);
        QCOMPARE(v["humidity"].toInt(), 53);
        QCOMPARE(v["dewPoint"].toInt(), 16);
        QCOMPARE(v["windSpeed"].toInt(), 11);
        QCOMPARE(v["windFrom"].toString(), QStringLiteral("Del este")); // 68°
        QCOMPARE(v["uvIndex"].toInt(), 9);
        QCOMPARE(v["uvLabel"].toString(), QStringLiteral("Muy alto"));
        QCOMPARE(v["sunrise"].toString(), QStringLiteral("06:08"));
        // The same, in the 12-hour format: no a. m. or p. m. for the sun.
        const QVariantMap h12 =
            Weather::buildView(sample(), at("2026-12-19T12:05"), at("2026-12-19T12:20"), false);
        QCOMPARE(h12["sunrise"].toString(), "6:08");
        QVERIFY(h12["sunset"].toString().startsWith("8:"));
        QCOMPARE(h12["hourly"].toList().constFirst().toMap()["label"].toString(), "1 pm");
        QCOMPARE(v["sunset"].toString(), QStringLiteral("20:19"));
        QCOMPARE(v["rain"].toString(), QStringLiteral("0 mm"));
        QCOMPARE(v["pressure"].toInt(), 1011);
        QCOMPARE(v["stale"].toBool(), false);
        QCOMPARE(v["age"].toString(), QString());
        const QVariantList days = v["forecast"].toList();
        QCOMPARE(days.size(), 6);
        QCOMPARE(days.first().toMap()["label"].toString(), QStringLiteral("Hoy"));
        QCOMPARE(days.first().toMap()["rainChance"].toInt(), 29);
        QCOMPARE(days.at(1).toMap()["label"].toString(), QStringLiteral("Dom"));
        const QVariantList hours = v["hourly"].toList();
        QCOMPARE(hours.size(), 12);
        QCOMPARE(hours.first().toMap()["label"].toString(), QStringLiteral("13"));
        QCOMPARE(hours.at(8).toMap()["icon"].toString(), QStringLiteral("cloud")); // 21:00
    }

    // Two days offline: "now" comes from the hourly slot, past days drop off.
    void viewWhenStale()
    {
        const QVariantMap v =
            Weather::buildView(sample(), at("2026-12-19T12:05"), at("2026-12-21T12:30"));
        QCOMPARE(v["available"].toBool(), true);
        QCOMPARE(v["stale"].toBool(), true);
        QCOMPARE(v["age"].toString(), QStringLiteral("hace 2 días"));
        QCOMPARE(v["pressure"].toInt(), 1007);
        QCOMPARE(v["pressureTrend"].toString(), QStringLiteral("Bajando"));
        QCOMPARE(v["rain"].toString(), QStringLiteral("3,6 mm"));
        QCOMPARE(v["forecast"].toList().size(), 5); // the 21st to the 25th
        QCOMPARE(v["forecast"].toList().first().toMap()["label"].toString(), QStringLiteral("Hoy"));
        QCOMPARE(Weather::buildView(sample(), at("2026-12-19T12:05"), at("2026-12-19T15:30"))["age"]
                     .toString(),
                 QStringLiteral("hace 3 h"));
        // Past the last hourly slot: nothing to show.
        QCOMPARE(Weather::buildView(sample(), at("2026-12-19T12:05"), at("2026-12-27T00:00"))
                     ["available"].toBool(),
                 false);
        QCOMPARE(Weather::buildView({}, {}, at("2026-12-19T12:00"))["available"].toBool(), false);
    }

    void describe_data()
    {
        QTest::addColumn<int>("code");
        QTest::addColumn<bool>("isDay");
        QTest::addColumn<QString>("label");
        QTest::addColumn<QString>("icon");
        QTest::newRow("clear day") << 0 << true << "Despejado" << "sun";
        QTest::newRow("clear night") << 0 << false << "Despejado" << "moon";
        QTest::newRow("partly") << 2 << true << "Parcialmente nublado" << "weather";
        QTest::newRow("drizzle") << 51 << true << "Llovizna" << "rain";
        QTest::newRow("showers") << 80 << true << "Chaparrones" << "rain";
        QTest::newRow("storm") << 95 << true << "Tormenta" << "storm";
        QTest::newRow("hail") << 99 << true << "Tormenta con granizo" << "storm";
        QTest::newRow("unknown") << 1234 << true << "Sin datos" << "cloud";
    }
    void describe()
    {
        QFETCH(int, code);
        QFETCH(bool, isDay);
        QFETCH(QString, label);
        QFETCH(QString, icon);
        const Weather::Condition c = Weather::describe(code, isDay);
        QCOMPARE(c.label, label);
        QCOMPARE(c.icon, icon);
    }

    void dayLabel()
    {
        const QDate today(2026, 12, 18); // a Friday
        QCOMPARE(Weather::dayLabel(today, today), QStringLiteral("Hoy"));
        QCOMPARE(Weather::dayLabel(today.addDays(1), today), QStringLiteral("Sáb"));
        QCOMPARE(Weather::dayLabel(today.addDays(3), today), QStringLiteral("Lun"));
        QCOMPARE(Weather::dayLabel(today.addDays(5), today), QStringLiteral("Mié"));
    }
    void windLabel_data()
    {
        QTest::addColumn<double>("degrees");
        QTest::addColumn<double>("speed");
        QTest::addColumn<QString>("label");
        QTest::newRow("north") << 0.0 << 10.0 << "Del norte";
        QTest::newRow("north, from the west side") << 350.0 << 10.0 << "Del norte";
        QTest::newRow("northeast") << 45.0 << 10.0 << "Del noreste";
        QTest::newRow("south") << 180.0 << 10.0 << "Del sur";
        QTest::newRow("southwest") << 225.0 << 10.0 << "Del suroeste";
        QTest::newRow("negative") << -45.0 << 10.0 << "Del noroeste";
        QTest::newRow("calm") << 90.0 << 1.0 << "Calma";
    }
    void windLabel()
    {
        QFETCH(double, degrees);
        QFETCH(double, speed);
        QFETCH(QString, label);
        QCOMPARE(Weather::windLabel(degrees, speed), label);
    }

    void weatherLabels()
    {
        QCOMPARE(Weather::uvLevel(2.4), QStringLiteral("Bajo"));
        QCOMPARE(Weather::uvLevel(2.6), QStringLiteral("Moderado"));
        QCOMPARE(Weather::uvLevel(7.4), QStringLiteral("Alto"));
        QCOMPARE(Weather::uvLevel(8.55), QStringLiteral("Muy alto"));
        QCOMPARE(Weather::uvLevel(11.0), QStringLiteral("Extremo"));
        QCOMPARE(Weather::trendLabel(std::nullopt), QString());
        QCOMPARE(Weather::trendLabel(1.4), QStringLiteral("Subiendo"));
        QCOMPARE(Weather::trendLabel(-0.4), QStringLiteral("Estable"));
        QCOMPARE(Weather::trendLabel(-2.6), QStringLiteral("Bajando"));
        QCOMPARE(Weather::ageLabel(30), QStringLiteral("hace 1 min"));
        QCOMPARE(Weather::ageLabel(3 * 3600 + 100), QStringLiteral("hace 3 h"));
        QCOMPARE(Weather::ageLabel(47 * 3600), QStringLiteral("hace 47 h"));
        QCOMPARE(Weather::ageLabel(50 * 3600), QStringLiteral("hace 2 días"));
        QCOMPARE(Weather::formatRain(0), QStringLiteral("0 mm"));
        QCOMPARE(Weather::formatRain(0.04), QStringLiteral("0 mm"));
        QCOMPARE(Weather::formatRain(3.6), QStringLiteral("3,6 mm"));
        QCOMPARE(Weather::formatRain(4.0), QStringLiteral("4 mm"));
        QCOMPARE(Weather::formatRain(12.34), QStringLiteral("12 mm"));
        QCOMPARE(Weather::staleLabel(false, "hace 3 h"), QStringLiteral("Sin conexión · hace 3 h"));
        QCOMPARE(Weather::staleLabel(true, "hace 3 h"), QStringLiteral("Sin actualizar · hace 3 h"));
        QCOMPARE(Weather::staleLabel(false, QString()), QStringLiteral("Sin conexión"));
    }

    void retryBackoff()
    {
        const int refresh = 30 * 60 * 1000;
        QCOMPARE(WeatherFetcher::retryDelayMs(0, refresh), refresh);
        QCOMPARE(WeatherFetcher::retryDelayMs(1, refresh), 60 * 1000);
        QCOMPARE(WeatherFetcher::retryDelayMs(2, refresh), 2 * 60 * 1000);
        QCOMPARE(WeatherFetcher::retryDelayMs(5, refresh), 16 * 60 * 1000);
        QCOMPARE(WeatherFetcher::retryDelayMs(6, refresh), refresh);
        QCOMPARE(WeatherFetcher::retryDelayMs(1000, refresh), refresh);
    }

    // The real fetcher against a local HTTP server: a good answer is saved,
    // errors back off, and coming back online retries at once.
    void fetcherSavesAndBacksOff()
    {
        FakeServer server;
        QVERIFY(server.listen(QHostAddress::LocalHost));
        QTemporaryDir dir;
        WeatherFetcher::Config config;
        config.endpoint = QUrl(QStringLiteral("http://127.0.0.1:%1/v1/forecast").arg(server.serverPort()));
        config.latitude = -31.2641;
        config.longitude = -64.3091;
        config.cachePath = dir.filePath("cache/weather.json");
        WeatherFetcher fetcher(config);
        QSignalSpy fetched(&fetcher, &WeatherFetcher::fetched);
        QSignalSpy failed(&fetcher, &WeatherFetcher::failed);

        // QTimer is a CoarseTimer by default: Qt may shift it up to 5 % to
        // batch wakeups, which saves power. The checks allow for that.
        server.status = 500;
        fetcher.fetchNow();
        QVERIFY(failed.wait(5000));
        QCOMPARE(fetcher.failures(), 1);
        QVERIFY2(fetcher.msUntilNext() > 50 * 1000 && fetcher.msUntilNext() <= 63 * 1000, QByteArray::number(fetcher.msUntilNext()));
        QVERIFY(!QFile::exists(config.cachePath));
        QVERIFY(server.lastRequest.contains("latitude=-31.2641"));

        server.status = 200;
        server.body = "{\"not\": \"a forecast\"}";
        fetcher.fetchNow();
        QVERIFY(failed.wait(5000));
        QCOMPARE(fetcher.failures(), 2);
        QVERIFY(fetcher.msUntilNext() > 110 * 1000);

        // Back online after a failure: fetch at once instead of waiting.
        server.body = sampleJson();
        fetcher.setOnline(false);
        fetcher.setOnline(true);
        QVERIFY(fetched.wait(5000));
        QCOMPARE(fetcher.failures(), 0);
        QVERIFY(fetcher.msUntilNext() > 29 * 60 * 1000);
        QFile saved(config.cachePath);
        QVERIFY(saved.open(QIODevice::ReadOnly));
        QCOMPARE(saved.readAll(), sampleJson());
        QCOMPARE(fetched.first().first().value<OpenMeteo::Forecast>().current.temperature, 26.6);
    }

    void backlightKeepsTheLightOn()
    {
        QCOMPARE(Backlight::clampLevel(0, 7), 1);   // never off from the UI
        QCOMPARE(Backlight::clampLevel(-3, 7), 1);
        QCOMPARE(Backlight::clampLevel(4, 7), 4);
        QCOMPARE(Backlight::clampLevel(99, 7), 7);
        QCOMPARE(Backlight::clampLevel(3, 0), 1);   // no device: harmless
    }

    void backlightTurnsOffAndBackOn()
    {
        QTemporaryDir root;
        const QString device = root.filePath("class/backlight/panel");
        QVERIFY(QDir().mkpath(device));
        const auto put = [&](const char *name, const QByteArray &value) {
            QFile file(device + '/' + name);
            return file.open(QIODevice::WriteOnly) && file.write(value) == value.size();
        };
        const auto brightness = [&] {
            QFile file(device + "/brightness");
            return file.open(QIODevice::ReadOnly) ? file.readAll() : QByteArray();
        };
        QVERIFY(put("max_brightness", "7") && put("brightness", "5"));
        qputenv("ESPRESSO_SYSFS_ROOT", QFile::encodeName(root.path()));
        const auto restore = qScopeGuard([] { qunsetenv("ESPRESSO_SYSFS_ROOT"); });
        {
            Backlight light;
            QVERIFY(light.isOn());
            light.setOn(false);
            QCOMPARE(brightness(), "0");
            QCOMPARE(light.level(), 5); // remembered
            light.setOn(true);
            QCOMPARE(brightness(), "5");
            light.setOn(false);
            light.setLevel(5); // the same level still turns it on
            QVERIFY(light.isOn());
            QCOMPARE(brightness(), "5");
            light.setOn(false);
        }
        QCOMPARE(brightness(), "5"); // closing the app leaves the light on

        QVERIFY(put("brightness", "0")); // the app died with the screen off
        const Backlight again;
        QCOMPARE(brightness(), "4");
        QVERIFY(again.isOn());
    }

    void orientationAxis()
    {
        const Orientation::Axis ym = Orientation::parseAxis(QStringLiteral("y-"));
        QCOMPARE(ym.index, 1); // the device's landscape axis
        QCOMPARE(ym.upSign, -1);
        const Orientation::Axis xm = Orientation::parseAxis(QStringLiteral("x-"));
        QCOMPARE(xm.index, 0);
        QCOMPARE(xm.upSign, -1);
        const Orientation::Axis yp = Orientation::parseAxis(QStringLiteral(" Y+ "));
        QCOMPARE(yp.index, 1);
        QCOMPARE(yp.upSign, 1);
        const Orientation::Axis bad = Orientation::parseAxis(QStringLiteral("w?"));
        QCOMPARE(bad.index, 0); // falls back to the default
    }

    void orientationClassify_data()
    {
        QTest::addColumn<double>("x");
        QTest::addColumn<double>("y");
        QTest::addColumn<double>("z");
        QTest::addColumn<int>("expected");
        // The device's axis, "y-": standing normally, gravity points along -y.
        QTest::newRow("standing normally") << 0.4 << -9.6 << -1.0 << int(Orientation::Normal);
        QTest::newRow("upside down") << -0.3 << 9.5 << -1.2 << int(Orientation::UpsideDown);
        QTest::newRow("flat on a table") << 0.1 << 0.1 << -9.6 << int(Orientation::Indeterminate);
        QTest::newRow("portrait (x axis)") << 9.7 << 0.5 << 0.4 << int(Orientation::Indeterminate);
        QTest::newRow("tilted 45 degrees") << 0.2 << -5.0 << -6.9 << int(Orientation::Indeterminate);
        QTest::newRow("leaning back but standing") << 0.5 << -8.0 << -5.5 << int(Orientation::Normal);
    }
    void orientationClassify()
    {
        QFETCH(double, x);
        QFETCH(double, y);
        QFETCH(double, z);
        QFETCH(int, expected);
        const Orientation::Axis axis = Orientation::parseAxis(QStringLiteral("y-"));
        QCOMPARE(int(Orientation::classify(x, y, z, axis)), expected);
    }

    void networkBars()
    {
        QCOMPARE(Network::barsFor(0), 0);
        QCOMPARE(Network::barsFor(1), 1);
        QCOMPARE(Network::barsFor(33), 1);
        QCOMPARE(Network::barsFor(34), 2);
        QCOMPARE(Network::barsFor(67), 3);
        QCOMPARE(Network::barsFor(100), 3);
        QVERIFY(!Network::isConnectedState(20)); // NM_STATE_DISCONNECTED
        QVERIFY(!Network::isConnectedState(40)); // NM_STATE_CONNECTING
        QVERIFY(Network::isConnectedState(70));  // NM_STATE_CONNECTED_GLOBAL
    }

    void meminfo()
    {
        const SystemInfo::Memory m = SystemInfo::parseMeminfo(
            "MemTotal:        1010684 kB\nMemFree:          586000 kB\nMemAvailable:     804864 kB\n");
        QCOMPARE(m.totalKb, 1010684);
        QCOMPARE(m.availableKb, 804864);
        QCOMPARE(SystemInfo::parseMeminfo("garbage").totalKb, 0);
    }

    void uptime()
    {
        QCOMPARE(SystemInfo::formatUptime(59), QStringLiteral("0 min"));
        QCOMPARE(SystemInfo::formatUptime(12 * 60), QStringLiteral("12 min"));
        QCOMPARE(SystemInfo::formatUptime(86400), "1 día y 0 h");
        QCOMPARE(SystemInfo::formatTemperature(52), "52 °C · Normal");
        QCOMPARE(SystemInfo::formatTemperature(80), "80 °C · Alta");
        QCOMPARE(SystemInfo::formatTemperature(-1), "—");
        QCOMPARE(SystemInfo::formatGb(1.24), "1,2 GB");
        QCOMPARE(SystemInfo::formatGb(3.98), "4 GB");
        QCOMPARE(SystemInfo::formatUptime(5 * 3600 + 7 * 60), QStringLiteral("5 h 7 min"));
        QCOMPARE(SystemInfo::formatUptime(3 * 86400 + 4 * 3600 + 59), QStringLiteral("3 días y 4 h"));
    }

    void wallpaperFollowsTheLibrary()
    {
        // The library does not exist yet when the clock starts.
        QTemporaryDir dir;
        const QString library = dir.filePath("photos");
        qputenv("ESPRESSO_PHOTOS", library.toUtf8());
        Wallpaper wallpaper;
        qunsetenv("ESPRESSO_PHOTOS");
        QVERIFY(!wallpaper.available());
        QCOMPARE(wallpaper.source(), QUrl());

        const auto file = [](const QColor &color) {
            QImage image(1024, 600, QImage::Format_RGB32);
            image.fill(color);
            QBuffer buffer;
            buffer.open(QIODevice::WriteOnly);
            image.save(&buffer, "png");
            return buffer.data();
        };
        PhotoStore store(library);
        const auto red = store.add(file(Qt::darkRed), "red.png");
        const auto white = store.add(file(Qt::white), "white.png");
        QVERIFY(red && white);
        QSignalSpy changed(&wallpaper, &Wallpaper::changed);
        const auto show = [&](const QString &id) {
            Slideshow s;
            s.show(id, QDateTime::currentDateTimeUtc());
            QVERIFY(s.save(library));
        };
        show(red->id);
        QTRY_COMPARE(wallpaper.path(), store.path(*red, PhotoStore::Screen));
        QCOMPARE(wallpaper.blurredPath(), store.path(*red, PhotoStore::Frost));
        QCOMPARE(wallpaper.dominant(), red->dominant);
        QCOMPARE(changed.size(), 1);

        show(white->id);
        QTRY_COMPARE(wallpaper.path(), store.path(*white, PhotoStore::Screen));
        QVERIFY(!wallpaper.hasDominant());
        QVERIFY(wallpaper.scrim() > 0.2);
        // Writing the same photo again (a new interval) is not a change.
        show(white->id);
        QTest::qWait(400);
        QCOMPARE(changed.size(), 2);

        show(QString());
        QTRY_VERIFY(!wallpaper.available());
    }

    // ---- Preferences: every test gets its own file, in a new folder --------

    void preferencesDefaults()
    {
        PreferencesFile file;
        const Preferences preferences;
        QCOMPARE(preferences.palette(), QString());
        QVERIFY(!preferences.night());
        QVERIFY(preferences.autoRotate());
        QVERIFY(!preferences.lockedUpsideDown());
    }

    void preferencesSurviveARestart()
    {
        PreferencesFile file;
        {
            Preferences preferences;
            QSignalSpy night(&preferences, &Preferences::nightChanged);
            preferences.setNight(true);
            preferences.setNight(true); // not a change
            QCOMPARE(night.size(), 1);
            preferences.setPalette("rosa");
            preferences.setAutoRotate(false);
            preferences.setLockedUpsideDown(true);
        } // closing the app writes at once
        const Preferences again;
        QVERIFY(again.night());
        QCOMPARE(again.palette(), "rosa");
        QVERIFY(!again.autoRotate());
        QVERIFY(again.lockedUpsideDown());
    }

    void preferencesAreWrittenOnceAfterTheLastChange()
    {
        PreferencesFile file;
        Preferences preferences;
        for (int i = 0; i < 5; ++i)
            preferences.setNight(!preferences.night());
        QVERIFY(!QFile::exists(file.path)); // still waiting
        QTRY_VERIFY(QFile::exists(file.path));
        // Only what changed: the other defaults are not frozen in the file.
        QCOMPARE(file.json(), QJsonObject({{"night", true}}));
    }

    void preferencesIgnoreBadFiles_data()
    {
        QTest::addColumn<QByteArray>("contents");
        QTest::newRow("empty") << QByteArray();
        QTest::newRow("cut short") << QByteArray(R"({"night": tr)");
        QTest::newRow("not an object") << QByteArray("[1, 2]");
        QTest::newRow("wrong types") << QByteArray(R"({"night": "yes", "autoRotate": 0, "palette": 7})");
        QTest::newRow("unknown palette") << QByteArray(R"({"palette": "fucsia"})");
    }
    void preferencesIgnoreBadFiles()
    {
        QFETCH(QByteArray, contents);
        PreferencesFile file;
        file.write(contents);
        Preferences preferences;
        QCOMPARE(preferences.palette(), QString());
        QVERIFY(!preferences.night());
        QVERIFY(preferences.autoRotate());
        // And the file is usable again after the next change.
        preferences.setNight(true);
        QTRY_VERIFY(file.json()["night"].toBool());
    }

    void preferencesKeepUnknownKeys()
    {
        PreferencesFile file;
        file.write(R"({"fromTheFuture": 42, "night": true})");
        {
            Preferences preferences;
            preferences.setNight(false);
        }
        QCOMPARE(file.json(), QJsonObject({{"fromTheFuture", 42}, {"night", false}}));
    }

    void preferencesRejectAnUnknownPalette()
    {
        PreferencesFile file;
        Preferences preferences;
        preferences.setPalette("ambar");
        preferences.setPalette("fucsia");
        QCOMPARE(preferences.palette(), "ambar");
        preferences.setPalette(QString()); // back to automatic
        QCOMPARE(preferences.palette(), QString());
    }

    void nightFromTheEnvironmentIsNotSaved()
    {
        PreferencesFile file;
        qputenv("ESPRESSO_NIGHT", "1");
        {
            Preferences preferences;
            QVERIFY(preferences.night());
            preferences.setPalette("azul");
        }
        qunsetenv("ESPRESSO_NIGHT");
        QCOMPARE(file.json(), QJsonObject({{"palette", "azul"}}));
    }
};

QTEST_GUILESS_MAIN(TestSystem)
#include "tst_system.moc"
