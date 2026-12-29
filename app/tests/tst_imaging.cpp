// SPDX-License-Identifier: MIT
// Unit tests for the imaging library: frosted copy, photo rendering, library.
#include "colorscience.h"
#include "frost.h"
#include "photorender.h"
#include "photostore.h"

#include <QBuffer>
#include <QDir>
#include <QFile>
#include <QImageWriter>
#include <QPainter>
#include <QTemporaryDir>
#include <QTest>
#include <cmath>

using namespace PhotoRender;

namespace {
QImage frost(const QImage &photo)
{
    return Frost::finished(Frost::blurred(photo, kScreen), kScreen);
}

QImage flat(const QSize &size, const QColor &color)
{
    QImage image(size, QImage::Format_RGB32);
    image.fill(color);
    return image;
}

// Red on the left, green in the middle, blue on the right: thirds.
QImage thirds(const QSize &size)
{
    QImage image = flat(size, QColor(30, 160, 40));
    QPainter painter(&image);
    painter.fillRect(0, 0, size.width() / 3, size.height(), QColor(200, 30, 30));
    painter.fillRect(size.width() * 2 / 3, 0, size.width(), size.height(), QColor(30, 30, 200));
    return image;
}

QByteArray encode(const QImage &image, const char *format,
                  QImageIOHandler::Transformations turn = QImageIOHandler::TransformationNone)
{
    QBuffer buffer;
    buffer.open(QIODevice::WriteOnly);
    QImageWriter writer(&buffer, format);
    writer.setTransformation(turn);
    writer.write(image);
    return buffer.data();
}

// The checksum of a PNG chunk (CRC-32), big endian.
QByteArray pngCrc(const QByteArray &chunk)
{
    quint32 crc = 0xffffffff;
    for (char byte : chunk) {
        crc ^= quint8(byte);
        for (int bit = 0; bit < 8; ++bit)
            crc = (crc >> 1) ^ (crc & 1 ? 0xedb88320 : 0);
    }
    crc = ~crc;
    return QByteArray::fromHex(QByteArray::number(crc, 16).rightJustified(8, '0'));
}

bool near(const QColor &a, const QColor &b, int tolerance = 12)
{
    return qAbs(a.red() - b.red()) <= tolerance && qAbs(a.green() - b.green()) <= tolerance
           && qAbs(a.blue() - b.blue()) <= tolerance;
}
} // namespace

class TestImaging : public QObject
{
    Q_OBJECT

private slots:
    void frostHasTheRequestedSize()
    {
        QImage photo(4000, 3000, QImage::Format_RGB32); // 4:3, cropped to 1024x600
        photo.fill(Qt::darkCyan);
        const QImage out = frost(photo);
        QCOMPARE(out.size(), QSize(1024, 600));
        QVERIFY(!out.hasAlphaChannel());
        QVERIFY(frost(QImage()).isNull());
    }

    void frostErasesDetail()
    {
        // A black and white checkerboard of 16 px squares: all detail, no area.
        QImage board(1024, 600, QImage::Format_RGB32);
        for (int y = 0; y < board.height(); ++y)
            for (int x = 0; x < board.width(); ++x)
                board.setPixel(x, y, ((x / 16 + y / 16) % 2) ? 0xffffffff : 0xff000000);
        const QImage out = frost(board);
        // What is left is an even grey (plus the dithering grain).
        int lo = 255, hi = 0;
        for (int y = 100; y < 500; y += 7)
            for (int x = 100; x < 900; x += 7) {
                const int g = qGray(out.pixel(x, y));
                lo = std::min(lo, g);
                hi = std::max(hi, g);
            }
        QVERIFY2(hi - lo <= 2 * Frost::kGrain + 6, qPrintable(QStringLiteral("grey spread %1..%2").arg(lo).arg(hi)));
        QVERIFY(lo > 100 && hi < 155);
    }

    void frostKeepsTheBigAreas()
    {
        // Red left half, blue right half: far from the seam the colors stay.
        QImage photo(1024, 600, QImage::Format_RGB32);
        QPainter painter(&photo);
        painter.fillRect(0, 0, 512, 600, QColor(200, 40, 40));
        painter.fillRect(512, 0, 512, 600, QColor(40, 40, 200));
        painter.end();
        const QImage out = frost(photo);
        const QColor left = out.pixelColor(40, 300);
        const QColor right = out.pixelColor(984, 300);
        const int tolerance = Frost::kGrain + 2;
        QVERIFY(qAbs(left.red() - 200) <= tolerance && qAbs(left.blue() - 40) <= tolerance);
        QVERIFY(qAbs(right.blue() - 200) <= tolerance && qAbs(right.red() - 40) <= tolerance);
        // ...and the seam turns into a wide, soft gradient.
        const QColor mid = out.pixelColor(512, 300);
        QVERIFY(qAbs(mid.red() - mid.blue()) < 40);
    }

    void cropRect_data()
    {
        QTest::addColumn<QSize>("photo");
        QTest::addColumn<double>("x");
        QTest::addColumn<double>("y");
        QTest::addColumn<double>("zoom");
        QTest::addColumn<QRect>("expected");
        const double nan = std::nan("");
        QTest::newRow("same shape") << QSize(2048, 1200) << 0.5 << 0.5 << 1.0 << QRect(0, 0, 2048, 1200);
        QTest::newRow("wide, centered") << QSize(3000, 1200) << 0.5 << 0.5 << 1.0 << QRect(476, 0, 2048, 1200);
        QTest::newRow("tall, top") << QSize(1024, 2000) << 0.5 << 0.0 << 1.0 << QRect(0, 0, 1024, 600);
        QTest::newRow("tall, bottom") << QSize(1024, 2000) << 0.5 << 1.0 << 1.0 << QRect(0, 1400, 1024, 600);
        QTest::newRow("zoom 2, corner") << QSize(2048, 1200) << 1.0 << 1.0 << 2.0 << QRect(1024, 600, 1024, 600);
        QTest::newRow("out of range") << QSize(2048, 1200) << -5.0 << 9.0 << 0.1 << QRect(0, 0, 2048, 1200);
        QTest::newRow("not numbers") << QSize(1024, 2000) << nan << nan << nan << QRect(0, 700, 1024, 600);
        QTest::newRow("tiny") << QSize(1, 1) << 0.5 << 0.5 << 3.0 << QRect(0, 0, 1, 1);
    }
    void cropRect()
    {
        QFETCH(QSize, photo);
        QFETCH(double, x);
        QFETCH(double, y);
        QFETCH(double, zoom);
        QTEST(PhotoRender::cropRect(photo, kScreen, {x, y, zoom}), "expected");
    }

    void cropStaysInsideThePhoto()
    {
        for (const QSize photo : {QSize(4928, 3280), QSize(1880, 2816), QSize(7, 5000), QSize(5000, 7), QSize(333, 777)})
            for (double x : {0.0, 0.33, 1.0})
                for (double zoom : {1.0, 1.7, 3.0}) {
                    const QRect r = PhotoRender::cropRect(photo, kScreen, {x, 1 - x, zoom});
                    QVERIFY(!r.isEmpty());
                    QVERIFY(QRect(QPoint(0, 0), photo).contains(r));
                }
    }

    void decodeShrinksBigPhotos()
    {
        QCOMPARE(decode(encode(flat({4000, 3000}, Qt::darkCyan), "jpeg")).size(), QSize(2048, 1536));
        QCOMPARE(decode(encode(flat({1500, 3000}, Qt::darkCyan), "png")).size(), QSize(1024, 2048));
        // Never enlarged.
        QCOMPARE(decode(encode(flat({640, 480}, Qt::darkCyan), "png")).size(), QSize(640, 480));
    }

    void decodeTurnsThePhotoUpright()
    {
        // Stored lying down, with "rotate 90°" in its EXIF, as phones do.
        const QImage upright = decode(encode(thirds({3000, 1500}), "jpeg", QImageIOHandler::TransformationRotate90));
        QCOMPARE(upright.size(), QSize(1024, 2048));
        QVERIFY(near(upright.pixelColor(500, 100), QColor(200, 30, 30)));
        QVERIFY(near(upright.pixelColor(500, 1950), QColor(30, 30, 200)));
    }

    void decodeFlattensTransparency()
    {
        QImage image(64, 64, QImage::Format_ARGB32);
        image.fill(QColor(255, 255, 255, 0));
        const QImage out = decode(encode(image, "png"));
        QVERIFY(!out.hasAlphaChannel());
        QCOMPARE(out.pixelColor(10, 10), QColor(Qt::black));
    }

    void decodeRefusesWhatIsNotAPicture()
    {
        QString error;
        QVERIFY(decode("<html>hola</html>", &error).isNull());
        QVERIFY(!error.isEmpty());
        QVERIFY(decode({}).isNull());
        // A tiny PNG whose header promises 20000x20000 pixels (1.5 GB decoded).
        QByteArray bomb = encode(flat({8, 8}, Qt::red), "png");
        bomb.replace(16, 8, QByteArray::fromHex("00004e2000004e20"));
        bomb.replace(29, 4, pngCrc(bomb.mid(12, 17)));
        QVERIFY(decode(bomb, &error).isNull());
        QCOMPARE(error, "too many pixels");
    }

    void renderShowsTheChosenPart()
    {
        const QImage photo = thirds({6000, 1000});
        const QColor sides[] = {QColor(200, 30, 30), QColor(30, 160, 40), QColor(30, 30, 200)};
        for (int i = 0; i < 3; ++i) {
            const Rendered r = render(photo, {i * 0.5, 0.5, 1});
            QCOMPARE(r.screen.size(), kScreen);
            QCOMPARE(r.thumb.size(), kThumb);
            QCOMPARE(r.frost.size(), QSize(256, 150));
            QVERIFY(near(r.screen.pixelColor(512, 300), sides[i]));
            // The color comes from what is shown, not from the whole photo.
            QVERIFY(ColorScience::hueDistance(ColorScience::toOklch(r.dominant).h,
                                              ColorScience::toOklch(sides[i]).h) < 10);
        }
        QVERIFY(render(QImage(), {}).screen.isNull());
    }

    void scrimGrowsWithTheLight()
    {
        QCOMPARE(scrimFor(flat(kScreen, Qt::black)), 0.0);
        double last = 0;
        for (int grey = 0; grey <= 255; grey += 15) {
            const double scrim = scrimFor(flat(kScreen, QColor(grey, grey, grey)));
            QVERIFY(scrim >= last && scrim <= kMaxScrim);
            last = scrim;
        }
        QVERIFY(last > 0.3);
    }

    void scrimMakesTheClockReadable()
    {
        const QColor sky(200, 215, 235);
        const double a = scrimFor(flat(kScreen, sky));
        QVERIFY(a > 0 && a < kMaxScrim);
        const QColor deep("#2A2D33"); // Grafito's
        // The gradient, then the scrim: what the GPU blends over the photo.
        const auto blend = [a](int photo, int shade) {
            const double veiled = photo + (shade - photo) * kGradient;
            return int(std::lround(veiled + (shade - veiled) * a));
        };
        const QColor behind(blend(sky.red(), deep.red()), blend(sky.green(), deep.green()), blend(sky.blue(), deep.blue()));
        QVERIFY(ColorScience::contrast(QColor("#BCBCFF"), behind) >= kClockContrast);
    }

    void scrimIgnoresWhatTheClockDoesNotCover()
    {
        QImage photo = flat(kScreen, QColor(20, 20, 30));
        QPainter painter(&photo);
        painter.fillRect(0, 400, 1024, 200, Qt::white);  // below the date
        painter.fillRect(480, 160, 70, 70, Qt::white);   // the sun
        painter.end();
        QCOMPARE(scrimFor(photo), 0.0);
    }

    void storeAddsAndLists()
    {
        QTemporaryDir dir;
        PhotoStore store(dir.filePath("library")); // created on the first import
        QVERIFY(store.photos().isEmpty());
        const auto a = store.add(encode(thirds({3000, 2000}), "jpeg"), "playa.jpg", {0, 0.5, 1});
        QTest::qSleep(2);
        const auto b = store.add(encode(flat({800, 600}, Qt::gray), "png"), "gris.png");
        QVERIFY(a && b);
        const QList<PhotoStore::Photo> photos = store.photos();
        QCOMPARE(photos.size(), 2);
        QCOMPARE(photos[0].id, a->id);
        QCOMPARE(photos[0].name, "playa.jpg");
        QCOMPARE(photos[0].crop.x, 0.0);
        QCOMPARE(photos[0].dominant, a->dominant);
        QCOMPARE(photos[0].scrim, a->scrim);
        QVERIFY(!photos[1].dominant.isValid());
        QCOMPARE(QImage(store.path(*a, PhotoStore::Source)).size(), QSize(2048, 1365));
        QCOMPARE(QImage(store.path(*a, PhotoStore::Screen)).size(), kScreen);
        QCOMPARE(QImage(store.path(*a, PhotoStore::Thumb)).size(), kThumb);
        QCOMPARE(QImage(store.path(*a, PhotoStore::Frost)).size(), QSize(256, 150));
    }

    void storeKeepsOneCopyOfTheSamePhoto()
    {
        QTemporaryDir dir;
        PhotoStore store(dir.path());
        const QByteArray file = encode(thirds({900, 600}), "png");
        const auto first = store.add(file, "a.png", {1, 1, 2});
        const auto second = store.add(file, "b.png");
        QCOMPARE(second->id, first->id);
        QCOMPARE(second->name, "a.png"); // the first one, with its crop
        QCOMPARE(second->crop.zoom, 2.0);
        QCOMPARE(store.photos().size(), 1);
    }

    void storeCropsAgain()
    {
        QTemporaryDir dir;
        PhotoStore store(dir.path());
        const auto before = store.add(encode(thirds({6000, 1000}), "png"), "x.png", {0, 0, 1});
        QVERIFY(store.setCrop(before->id, {1, 0, 1}));
        const auto after = store.photo(before->id);
        QCOMPARE(after->rev, 2);
        QCOMPARE(after->crop.x, 1.0);
        QVERIFY(near(QImage(store.path(*after, PhotoStore::Screen)).pixelColor(512, 300), QColor(30, 30, 200)));
        QVERIFY(after->dominant != before->dominant);
        QVERIFY(!QFile::exists(store.path(*before, PhotoStore::Screen)));
        // source, meta and one set of three pictures: nothing left behind.
        QCOMPARE(QDir(dir.filePath(before->id)).entryList(QDir::Files).size(), 5);
        // The same crop again does no work.
        QVERIFY(store.setCrop(before->id, {1, 0, 1}));
        QCOMPARE(store.photo(before->id)->rev, 2);
        QVERIFY(!store.setCrop("0123456789abcdef", {}));
    }

    void storeRemoves()
    {
        QTemporaryDir dir;
        PhotoStore store(dir.path());
        const auto p = store.add(encode(thirds({600, 400}), "png"), "x.png");
        QVERIFY(store.remove(p->id));
        QVERIFY(store.photos().isEmpty());
        QVERIFY(!QFile::exists(dir.filePath(p->id)));
        QVERIFY(!store.remove(p->id));
    }

    void storeSurvivesACutImport()
    {
        QTemporaryDir dir;
        PhotoStore store(dir.path());
        const QByteArray file = encode(thirds({600, 400}), "png");
        const QString id = store.add(file, "x.png")->id;
        // Power went during an import, and another photo lost its meta.json.
        QVERIFY(QDir().rename(dir.filePath(id), dir.filePath(".new-" + id)));
        QVERIFY(QDir().mkpath(dir.filePath(id)));
        QVERIFY(store.photos().isEmpty());
        QVERIFY(store.add(file, "x.png"));
        QCOMPARE(store.photos().size(), 1);
        QVERIFY(!QFile::exists(dir.filePath(".new-" + id)));
    }

    void storeRefusesForeignIds()
    {
        QTemporaryDir dir;
        PhotoStore store(dir.filePath("library"));
        QFile meta(dir.filePath("meta.json"));
        QVERIFY(meta.open(QIODevice::WriteOnly));
        meta.write(R"({"rev":1,"added":"2026-12-29T12:00:00.000Z"})");
        meta.close();
        for (const char *id : {"..", "../", "", "0123456789ABCDEF", "0123456789abcde/", "0123456789abcdef0"}) {
            QVERIFY(!PhotoStore::isId(id));
            QVERIFY(!store.photo(id));
            QVERIFY(!store.remove(id));
        }
        QVERIFY(QFile::exists(dir.filePath("meta.json")));
        PhotoStore::Photo forged;
        forged.id = "../../etc";
        QVERIFY(store.path(forged, PhotoStore::Source).isEmpty());
        QString error;
        QVERIFY(!store.add("no es una foto", "x.jpg", {}, &error));
        QVERIFY(!error.isEmpty());
        QVERIFY(store.photos().isEmpty());
    }
};

QTEST_GUILESS_MAIN(TestImaging)
#include "tst_imaging.moc"
