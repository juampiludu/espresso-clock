// SPDX-License-Identifier: MIT
// Unit tests for the C++ part of EspressoClock.Ui.
#include "iconprovider.h"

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
