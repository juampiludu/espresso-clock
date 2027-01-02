// SPDX-License-Identifier: MIT
// Unit tests for the C++ part of EspressoClock.Ui.
#include "colorscience.h"
#include "iconprovider.h"
#include "palettes.h"
#include "photorender.h"
#include "qrcode.h"
#include "qrprovider.h"
#include "roundedprovider.h"

#include <QJSEngine>
#include <QTemporaryDir>
#include <QTest>

class TestUi : public QObject
{
    Q_OBJECT

private:
    // Counts pixels close to the given color (anti-aliased edges excluded).
    static int pixelsLike(const QImage &image, const QColor &color)
    {
        int count = 0;
        for (int y = 0; y < image.height(); ++y)
            for (int x = 0; x < image.width(); ++x) {
                const QColor c = image.pixelColor(x, y);
                if (c.alpha() > 240 && qAbs(c.red() - color.red()) < 8
                    && qAbs(c.green() - color.green()) < 8 && qAbs(c.blue() - color.blue()) < 8)
                    ++count;
            }
        return count;
    }

private slots:
    void palettesAreLegible()
    {
        const QList<Palette> &palettes = Palettes::all();
        QCOMPARE(palettes.size(), 9);
        for (const Palette &p : palettes) {
            // WCAG AAA for normal text is 7:1.
            QVERIFY2(ColorScience::contrast(p.onAccent, p.accent) >= 7.0, qPrintable(p.id));
            QVERIFY2(ColorScience::contrast(Qt::white, p.deep) >= 7.0, qPrintable(p.id));
            // The slider's icon is drawn in onAccent on the tertiary fill: an
            // icon, not text, needs 3:1 (WCAG 1.4.11); keep a margin.
            QVERIFY2(ColorScience::contrast(p.onAccent, p.slider) >= 4.5, qPrintable(p.id));
        }
    }

    void palettesFitTheScrimMath()
    {
        // PhotoRender::scrimFor() works without knowing the palette.
        for (const Palette &p : Palettes::all()) {
            QVERIFY2(ColorScience::luminance(p.accent) >= PhotoRender::kInkLuminance, qPrintable(p.id));
            QVERIFY2(ColorScience::luminance(p.deep) <= PhotoRender::kShadeLuminance, qPrintable(p.id));
        }
    }

    void tertiaryTurnsTheHue()
    {
        for (const Palette &p : Palettes::all()) {
            const ColorScience::Oklch a = ColorScience::toOklch(p.accent);
            const ColorScience::Oklch t = ColorScience::toOklch(p.slider);
            QVERIFY2(qAbs(t.L - 0.74) < 0.01, qPrintable(p.id));
            if (p.id != QLatin1String("grafito")) // nearly grey: its hue is noise
                QVERIFY2(ColorScience::hueDistance(t.h, a.h + 60) < 4, qPrintable(p.id));
        }
        // An sRGB corner cannot hold C 0.09 at L 0.74 in every hue: the
        // chroma gives way, the hue stays.
        const QColor c = ColorScience::fromOklchInGamut({0.74, 0.3, 140});
        QVERIFY(ColorScience::hueDistance(ColorScience::toOklch(c).h, 140) < 2);
    }

    void pickSnapsToTheNearestPalette_data()
    {
        QTest::addColumn<QColor>("suggestion");
        QTest::addColumn<QString>("expected");
        QTest::newRow("sky blue") << QColor(0x3C, 0x5A, 0x8C) << "azul";
        QTest::newRow("neon green") << QColor(0x39, 0xFF, 0x14) << "salvia";
        QTest::newRow("angry red") << QColor(0xFF, 0x1A, 0x1A) << "terracota";
        QTest::newRow("neon cyan") << QColor(0x00, 0xE5, 0xFF) << "turquesa";
        QTest::newRow("sunset") << QColor(0xE0, 0xA0, 0x30) << "ambar";
        QTest::newRow("violet") << QColor(0xB0, 0x4C, 0xC8) << "lavanda";
        QTest::newRow("grey") << QColor(0x8A, 0x8A, 0x8A) << "grafito";
        QTest::newRow("unknown") << QColor() << "grafito";
    }

    void pickSnapsToTheNearestPalette()
    {
        QFETCH(QColor, suggestion);
        QFETCH(QString, expected);
        QCOMPARE(Palettes::pickFor(suggestion).id, expected);
    }

    void byIdFallsBackToGrafito()
    {
        Palettes palettes;
        QCOMPARE(palettes.byId(QStringLiteral("rosa")).name, QStringLiteral("Rosa"));
        QCOMPARE(palettes.byId(QStringLiteral("nope")).id, QStringLiteral("grafito"));
    }

    void calendarMath()
    {
        QJSEngine engine;
        QJSValue cal = engine.importModule(QStringLiteral(CALENDAR_MJS));
        QVERIFY2(!cal.isError(), qPrintable(cal.toString()));
        auto call = [&](const char *name, const QJSValueList &args) {
            const QJSValue result = cal.property(QLatin1StringView(name)).call(args);
            if (result.isError())
                qWarning() << result.toString();
            return result;
        };
        auto date = [&](int y, int m, int d) {
            return engine.evaluate(QStringLiteral("new Date(%1, %2, %3)").arg(y).arg(m).arg(d));
        };
        // ISO weeks: 2026-01-01 is a Thursday (week 1); 2027-01-01 a Friday (week 53 of 2026).
        QCOMPARE(call("isoWeek", {date(2026, 0, 1)}).toInt(), 1);
        QCOMPARE(call("isoWeek", {date(2026, 11, 18)}).toInt(), 51);
        QCOMPARE(call("isoWeek", {date(2027, 0, 1)}).toInt(), 53);

        // December 2026 starts on a Tuesday: the grid starts on Monday 30 Nov.
        const QJSValue marks = engine.evaluate(
            "({'2026-12-25': {holiday: true, event: true}, '2026-11-30': {holiday: true}})");
        const QJSValue cells = call("monthCells", {2026, 11, date(2026, 11, 18), marks});
        QCOMPARE(cells.property(QStringLiteral("length")).toInt(), 42);
        QCOMPARE(cells.property(0).property(QStringLiteral("day")).toInt(), 30);
        QVERIFY(!cells.property(0).property(QStringLiteral("inMonth")).toBool());
        QVERIFY(!cells.property(0).property(QStringLiteral("holiday")).toBool()); // of another month
        const QJSValue today = cells.property(18); // Friday 18
        QCOMPARE(today.property(QStringLiteral("day")).toInt(), 18);
        QVERIFY(today.property(QStringLiteral("isToday")).toBool());
        QVERIFY(!today.property(QStringLiteral("event")).toBool());
        QVERIFY(cells.property(25).property(QStringLiteral("holiday")).toBool());
        QVERIFY(cells.property(25).property(QStringLiteral("event")).toBool());
        // A month that starts on a Monday shows no days of the one before.
        QCOMPARE(call("dayKey", {call("firstCell", {2027, 1})}).toString(), QStringLiteral("2027-2-1"));
        QCOMPARE(call("isoDay", {date(2027, 0, 5)}).toString(), QStringLiteral("2027-01-05"));
    }

    void rendersInTheRequestedColorAndSize()
    {
        const QColor accent(0x9C, 0xC3, 0xFF);
        const QImage image = IconProvider::render(QStringLiteral("clock"), accent, QSize(48, 48));
        QCOMPARE(image.size(), QSize(48, 48));
        QVERIFY2(pixelsLike(image, accent) > 50, "the stroke should use the requested color");
        QCOMPARE(pixelsLike(image, Qt::white), 0);
    }

    void parsesTheImageId()
    {
        IconProvider provider;
        QSize size;
        const QImage image = provider.requestImage(QStringLiteral("wifi/ff9c8f"), &size, QSize(32, 32));
        QCOMPARE(size, QSize(32, 32));
        QVERIFY(pixelsLike(image, QColor(0xFF, 0x9C, 0x8F)) > 10);
    }

    void unknownIconIsTransparent()
    {
        QTest::ignoreMessage(QtWarningMsg, "IconProvider: unknown icon \"nope\"");
        const QImage image = IconProvider::render(QStringLiteral("nope"), Qt::white, QSize(24, 24));
        QCOMPARE(image.size(), QSize(24, 24));
        for (int y = 0; y < 24; ++y)
            for (int x = 0; x < 24; ++x)
                QCOMPARE(image.pixelColor(x, y).alpha(), 0);
    }

    // Module by module against python-qrcode 8, a well known encoder.
    void qrCodeMatchesTheReference()
    {
        const QByteArray expected =
            "#######.######.#..#######"
            "#.....#..#..##....#.....#"
            "#.###.#..####.#...#.###.#"
            "#.###.#.####....#.#.###.#"
            "#.###.#.###.#.##..#.###.#"
            "#.....#.#.#.....#.#.....#"
            "#######.#.#.#.#.#.#######"
            "........#.####.##........"
            "#...#.#####.##..######..#"
            ".####..###..####.#.###.#."
            ".##.#.####.#...###.#.##.."
            "#.#.#..##...#.#..##.#.##."
            "###...#..##..###..#..####"
            "###.##..###.#..#...##..#."
            "..#.#.#..#.######.##.##.."
            "...#.....#.#.#.####..###."
            "###..##.###.##.########.."
            "........###..####...#.#.."
            "#######.#.#.....#.#.##..."
            "#.....#...#.#.###...#####"
            "#.###.#.#..#.##.#####.#.#"
            "#.###.#..##.#...#.#..####"
            "#.###.#..#.####.#.#....#."
            "#.....#..#.#.#...#.#####."
            "#######.###.##...##...###";
        const QImage code = QrCode::encode("http://192.168.1.5");
        QCOMPARE(code.size(), QSize(25, 25));
        QByteArray modules;
        for (int y = 0; y < 25; ++y)
            for (int x = 0; x < 25; ++x)
                modules += code.pixelColor(x, y) == Qt::black ? '#' : '.';
        QCOMPARE(modules, expected);
    }

    void qrCodeSizes()
    {
        QCOMPARE(QrCode::encode(QByteArray(14, 'x')).width(), 21);
        QCOMPARE(QrCode::encode(QByteArray(15, 'x')).width(), 25);
        QCOMPARE(QrCode::encode(QByteArray(27, 'x')).width(), 29);
        QCOMPARE(QrCode::encode(QByteArray(QrCode::kMaxBytes, 'x')).width(), 29);
        QVERIFY(QrCode::encode(QByteArray(QrCode::kMaxBytes + 1, 'x')).isNull());
        QVERIFY(QrCode::encode({}).isNull());

        // Every module as large as the others: 11 whole pixels, centered.
        QSize size;
        const QImage image = QrProvider().requestImage("http%3A%2F%2F192.168.1.5", &size, QSize(292, 292));
        QCOMPARE(size, QSize(292, 292));
        QCOMPARE(image.pixelColor(7, 7), QColor(Qt::white));
        QCOMPARE(image.pixelColor(8, 8), QColor(Qt::black));
        QCOMPARE(image.pixelColor(8 + 7 * 11 - 1, 8), QColor(Qt::black)); // the finder is 7 wide
        QCOMPARE(image.pixelColor(8 + 7 * 11, 8), QColor(Qt::white));
    }

    void roundedPictures()
    {
        QTemporaryDir dir;
        QImage photo(320, 188, QImage::Format_RGB32);
        photo.fill(Qt::darkCyan);
        const QString path = dir.filePath("con espacio.png");
        QVERIFY(photo.save(path));
        QSize size;
        const QImage image = RoundedProvider().requestImage(
            "22/" + QString::fromLatin1(QUrl::toPercentEncoding(path)), &size, QSize(202, 118));
        QCOMPARE(size, QSize(202, 118));
        for (const QPoint corner : {QPoint(0, 0), QPoint(201, 0), QPoint(0, 117), QPoint(201, 117)})
            QCOMPARE(image.pixelColor(corner).alpha(), 0);
        for (const QPoint inside : {QPoint(100, 60), QPoint(22, 0), QPoint(0, 60), QPoint(201, 60), QPoint(100, 117)})
            QCOMPARE(image.pixelColor(inside), QColor(Qt::darkCyan));
        QVERIFY(RoundedProvider().requestImage("22/%2Fnope.jpg", &size, QSize(10, 10)).isNull());
    }
};

QTEST_MAIN(TestUi)
#include "tst_ui.moc"
