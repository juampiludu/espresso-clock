// SPDX-License-Identifier: MIT
// Unit tests for the C++ part of EspressoClock.Ui.
#include "colorscience.h"
#include "iconprovider.h"
#include "palettes.h"
#include "photorender.h"

#include <QJSEngine>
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
        const QJSValue cells = call("monthCells", {2026, 11, date(2026, 11, 18)});
        QCOMPARE(cells.property(QStringLiteral("length")).toInt(), 42);
        QCOMPARE(cells.property(0).property(QStringLiteral("day")).toInt(), 30);
        QVERIFY(!cells.property(0).property(QStringLiteral("inMonth")).toBool());
        const QJSValue today = cells.property(18); // Friday 18
        QCOMPARE(today.property(QStringLiteral("day")).toInt(), 18);
        QVERIFY(today.property(QStringLiteral("isToday")).toBool());
        QCOMPARE(cells.property(25).property(QStringLiteral("holiday")).toString(), QStringLiteral("Navidad"));

        const QJSValue may = call("holidaysOf", {4});
        QCOMPARE(may.property(QStringLiteral("length")).toInt(), 2);
        QCOMPARE(may.property(0).property(QStringLiteral("day")).toInt(), 1);
        QCOMPARE(call("holidaysOf", {1}).property(QStringLiteral("length")).toInt(), 0);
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
};

QTEST_MAIN(TestUi)
#include "tst_ui.moc"
