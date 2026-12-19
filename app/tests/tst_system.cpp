// SPDX-License-Identifier: MIT
// Unit tests for the pure logic of EspressoClock.System.
#include "backlight.h"
#include "battery.h"
#include "clock.h"
#include "colorscience.h"
#include "network.h"
#include "orientation.h"
#include "systeminfo.h"
#include "weather.h"

#include <QDir>
#include <QFile>
#include <QFileInfo>
#include <QImage>
#include <QPainter>
#include <QTemporaryDir>
#include <QTest>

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

    void readWithoutBattery()
    {
        QTemporaryDir root;
        writeAttribute(root.path(), "class/power_supply/ac/type", "Mains");
        QVERIFY(!Battery::read(root.path()).valid);
        QVERIFY(!Battery::read(root.path() + "/does-not-exist").valid);
    }
    // A real Open-Meteo response, saved in app/dev (2026-12-18, Córdoba).
    void parseOpenMeteo()
    {
        QFile file(QFINDTESTDATA("../dev/open-meteo-sample.json"));
        QVERIFY(file.open(QIODevice::ReadOnly));
        const Weather::Snapshot s = Weather::parse(file.readAll());
        QVERIFY(s.valid);
        QCOMPARE(s.time, QDateTime(QDate(2026, 12, 18), QTime(19, 45)));
        QCOMPARE(s.temperature, 24.5);
        QCOMPARE(s.feelsLike, 27.2);
        QCOMPARE(s.code, 2);
        QVERIFY(s.isDay);
        QCOMPARE(s.days.size(), 6);
        QCOMPARE(s.days.first().date, QDate(2026, 12, 18));
        QCOMPARE(s.days.first().code, 80);
        QCOMPARE(s.days.first().high, 25.9);
        QCOMPARE(s.days.first().low, 19.7);
    }

    void parseRejectsGarbage()
    {
        QVERIFY(!Weather::parse("").valid);
        QVERIFY(!Weather::parse("not json").valid);
        QVERIFY(!Weather::parse(R"({"current": {"temperature_2m": 20}})").valid);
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
    void backlightKeepsTheLightOn()
    {
        QCOMPARE(Backlight::clampLevel(0, 7), 1);   // never off from the UI
        QCOMPARE(Backlight::clampLevel(-3, 7), 1);
        QCOMPARE(Backlight::clampLevel(4, 7), 4);
        QCOMPARE(Backlight::clampLevel(99, 7), 7);
        QCOMPARE(Backlight::clampLevel(3, 0), 1);   // no device: harmless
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
        QCOMPARE(SystemInfo::formatUptime(5 * 3600 + 7 * 60), QStringLiteral("5 h 7 min"));
        QCOMPARE(SystemInfo::formatUptime(3 * 86400 + 4 * 3600 + 59), QStringLiteral("3 d 4 h"));
    }
};

QTEST_GUILESS_MAIN(TestSystem)
#include "tst_system.moc"
