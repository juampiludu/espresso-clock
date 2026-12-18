// SPDX-License-Identifier: MIT
// Unit tests for the pure logic of EspressoClock.System.
#include "battery.h"
#include "clock.h"

#include <QDir>
#include <QFile>
#include <QFileInfo>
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
};

QTEST_GUILESS_MAIN(TestSystem)
#include "tst_system.moc"
