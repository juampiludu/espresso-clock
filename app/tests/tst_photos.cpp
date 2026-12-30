// SPDX-License-Identifier: MIT
// The slideshow's rules, the photo service over real HTTP requests, and the
// clock's model of the library (Photos) against that service.
#include "photos.h"
#include "photoservice.h"

#include <QBuffer>
#include <QHostAddress>
#include <QJsonArray>
#include <QJsonDocument>
#include <QJsonObject>
#include <QNetworkAccessManager>
#include <QNetworkReply>
#include <QPainter>
#include <QSet>
#include <QSignalSpy>
#include <QTemporaryDir>
#include <QTest>

namespace {
const QDateTime kNoon(QDate(2026, 12, 29), QTime(12, 0), QTimeZone::UTC);

QByteArray jpeg(const QColor &left, const QColor &right)
{
    QImage image(1600, 600, QImage::Format_RGB32);
    image.fill(left);
    QPainter(&image).fillRect(800, 0, 800, 600, right);
    QBuffer buffer;
    buffer.open(QIODevice::WriteOnly);
    image.save(&buffer, "jpeg");
    return buffer.data();
}

struct Reply {
    int status = 0;
    QByteArray body;
    QHttpHeaders headers;
    QJsonObject json() const { return QJsonDocument::fromJson(body).object(); }
};
} // namespace

class TestPhotos : public QObject
{
    Q_OBJECT

    QNetworkAccessManager m_network;
    std::unique_ptr<QTemporaryDir> m_dir;
    std::unique_ptr<PhotoService> m_service;

    Reply send(const QByteArray &verb, const QString &path, const QByteArray &body = {},
               const QByteArray &origin = {}, const QByteArray &host = {})
    {
        QNetworkRequest request(QUrl(QStringLiteral("http://127.0.0.1:%1%2").arg(m_service->port()).arg(path)));
        request.setHeader(QNetworkRequest::ContentTypeHeader, "application/octet-stream");
        if (!origin.isEmpty())
            request.setRawHeader("Origin", origin);
        if (!host.isEmpty())
            request.setRawHeader("Host", host);
        std::unique_ptr<QNetworkReply> reply(m_network.sendCustomRequest(request, verb, body));
        QSignalSpy finished(reply.get(), &QNetworkReply::finished);
        if (!finished.wait(10000))
            return {};
        return {reply->attribute(QNetworkRequest::HttpStatusCodeAttribute).toInt(), reply->readAll(), reply->headers()};
    }
    QJsonObject state() { return send("GET", "/api/state").json(); }
    QString add(const QColor &left, const QColor &right)
    {
        return send("POST", "/api/photos?name=a.jpg", jpeg(left, right)).json()["id"].toString();
    }

private slots:
    void init()
    {
        m_dir = std::make_unique<QTemporaryDir>();
        m_service = std::make_unique<PhotoService>(m_dir->path());
        QVERIFY(m_service->listen(QHostAddress::LocalHost, 0));
    }
    void cleanup()
    {
        m_network.clearConnectionCache();
        m_service.reset();
        m_dir.reset();
    }

    // ---- Slideshow

    void roundsShowEveryPhotoOnce()
    {
        const QStringList library{"a", "b", "c", "d", "e"};
        Slideshow show;
        show.off = {"e"};
        show.reconcile(library, kNoon);
        for (int round = 0; round < 20; ++round) {
            const QString first = show.current;
            QSet<QString> seen{first};
            for (int i = 0; i < 3; ++i) {
                const QString before = show.current;
                QVERIFY(show.advance(library, kNoon));
                QVERIFY(show.current != before);
                seen.insert(show.current);
            }
            QCOMPARE(seen, (QSet<QString>{"a", "b", "c", "d"}));
            const QString last = show.current;
            QVERIFY(show.advance(library, kNoon)); // the next round
            QVERIFY(show.current != last);
        }
    }

    void inOrderGoesAround()
    {
        const QStringList library{"a", "b", "c", "d"};
        Slideshow show;
        show.shuffle = false;
        show.off = {"c"};
        show.reconcile(library, kNoon);
        QString seen;
        for (int i = 0; i < 5; ++i) {
            seen += show.current;
            QVERIFY(show.advance(library, kNoon));
        }
        QCOMPARE(seen, "abdab");
        show.show("c", kNoon); // shown by hand, though out of the rotation
        QVERIFY(show.advance(library, kNoon));
        QCOMPARE(show.current, "d");
    }

    void nextChange()
    {
        Slideshow show;
        show.show("a", kNoon);
        QCOMPARE(show.next({"a", "b"}), kNoon.addSecs(1800));
        QVERIFY(!show.next({"a"}).isValid());
        show.off = {"b"};
        QVERIFY(!show.next({"a", "b"}).isValid());
        show.off.clear();
        show.every = 0;
        QVERIFY(!show.next({"a", "b"}).isValid());
    }

    void onePhotoStays()
    {
        Slideshow show;
        show.reconcile({"a"}, kNoon);
        QCOMPARE(show.current, "a");
        QVERIFY(!show.advance({"a"}, kNoon.addSecs(3600)));
        QCOMPARE(show.current, "a");
        QCOMPARE(show.remaining(kNoon.addSecs(3600)), 30 * 60'000); // and waits again
    }

    void aDeletedPhotoIsReplaced()
    {
        Slideshow show;
        show.off = {"b", "c"};
        show.show("a", kNoon);
        show.reconcile({"b", "c"}, kNoon); // none in rotation, but one must show
        QCOMPARE(show.current, "b");
        show.reconcile({}, kNoon);
        QVERIFY(show.current.isEmpty());
        QVERIFY(show.off.isEmpty() && show.round.isEmpty());
        QCOMPARE(show.remaining(kNoon), -1);
    }

    void remainingTime()
    {
        Slideshow show;
        show.show("a", kNoon);
        QCOMPARE(show.remaining(kNoon.addSecs(600)), 20 * 60'000);
        QCOMPARE(show.remaining(kNoon.addDays(2)), 0);
        QCOMPARE(show.remaining(kNoon.addDays(-2)), 30 * 60'000); // the date was set back
        show.every = 0;
        QCOMPARE(show.remaining(kNoon.addDays(2)), -1);
    }

    void showIsKeptOnDisk()
    {
        QTemporaryDir dir;
        Slideshow show;
        show.every = 1440;
        show.shuffle = false;
        show.off = {"b"};
        show.show("a", kNoon);
        QVERIFY(show.save(dir.path()));
        const Slideshow read = Slideshow::load(dir.path());
        QCOMPARE(read.current, "a");
        QCOMPARE(read.since, kNoon);
        QCOMPARE(read.every, 1440);
        QCOMPARE(read.shuffle, false);
        QCOMPARE(read.off, show.off);
        QCOMPARE(read.round, show.round);
    }

    // ---- Service

    void servesThePage()
    {
        const QList<std::pair<QString, QByteArray>> files{{"/", "text/html"}, {"/app.js", "text/javascript"},
            {"/style.css", "text/css"}, {"/icon.svg", "image/svg+xml"}, {"/outfit.ttf", "font/ttf"},
            {"/heic.js", "text/javascript"}, {"/libheif-1.23.7/libheif.js", "text/javascript"},
            {"/libheif-1.23.7/libheif.wasm", "application/wasm"}};
        for (const auto &[path, type] : files) {
            const Reply reply = send("GET", path);
            QCOMPARE(reply.status, 200);
            QVERIFY(!reply.body.isEmpty());
            QVERIFY(reply.headers.value("Content-Type").startsWith(type));
            QVERIFY(reply.headers.value("Content-Security-Policy").contains("default-src 'self'"));
        }
        QCOMPARE(send("GET", "/etc/passwd").status, 404);
    }

    void uploadsAndServesAPhoto()
    {
        const Reply reply = send("POST", "/api/photos?name=D%C3%ADa%20%26%20noche.jpg", jpeg(Qt::darkRed, Qt::darkRed));
        QCOMPARE(reply.status, 201);
        QCOMPARE(reply.json()["name"].toString(), "Día & noche.jpg");
        QCOMPARE(reply.json()["accent"].toString().toUpper(), "#FCAF91"); // Terracota
        const QString id = reply.json()["id"].toString();
        const QJsonObject after = state();
        QCOMPARE(after["photos"].toArray().size(), 1);
        QCOMPARE(after["current"].toString(), id); // the first photo shows at once
        const QList<std::pair<QString, QSize>> kinds{
            {"screen", {1024, 600}}, {"thumb", {320, 188}}, {"frost", {256, 150}}, {"source", {1600, 600}}};
        for (const auto &[kind, size] : kinds) {
            const Reply picture = send("GET", "/photos/" + id + "/1/" + kind);
            QCOMPARE(picture.status, 200);
            QCOMPARE(QImage::fromData(picture.body).size(), size);
            QVERIFY(picture.headers.value("Cache-Control").contains("immutable"));
        }
        QCOMPARE(send("GET", "/photos/" + id + "/2/screen").status, 404);
        QCOMPARE(send("GET", "/photos/" + id + "/1/meta.json").status, 404);
        QCOMPARE(send("GET", "/photos/..%2F..%2Fetc/1/screen").status, 404);
    }

    void tellsTheProgressOfABatch()
    {
        QVERIFY(!state().contains("receiving"));
        QCOMPARE(send("POST", "/api/photos?name=a&n=1&of=2", jpeg(Qt::darkRed, Qt::darkRed)).status, 201);
        QCOMPARE(state()["receiving"].toObject(), (QJsonObject{{"number", 1}, {"of", 2}}));
        QCOMPARE(send("POST", "/api/photos?name=b&n=2&of=2", "no es una foto").status, 422);
        QVERIFY(!state().contains("receiving"));
        QCOMPARE(send("POST", "/api/photos?name=c&n=-4&of=x", jpeg(Qt::darkBlue, Qt::darkBlue)).status, 201);
        QVERIFY(!state().contains("receiving"));
    }

    void refusesBadUploads()
    {
        QCOMPARE(send("POST", "/api/photos?name=x", "no es una foto").status, 422);
        // The server answers 413 and hangs up without reading it all, so the
        // client may only see the connection drop.
        const int big = send("POST", "/api/photos?name=x", QByteArray(PhotoService::kMaxUpload + 1, 'x')).status;
        QVERIFY2(big == 413 || big == 0, qPrintable(QString::number(big)));
        QVERIFY(state()["photos"].toArray().isEmpty());
    }

    void cropsAgain()
    {
        const QString id = add(Qt::darkRed, Qt::darkBlue);
        const Reply reply = send("PATCH", "/api/photos/" + id, R"({"crop":{"x":1,"y":0.5,"zoom":3}})");
        QCOMPARE(reply.status, 200);
        const QJsonObject photo = reply.json()["photos"][0].toObject();
        QCOMPARE(photo["rev"].toInt(), 2);
        QCOMPARE(photo["crop"]["zoom"].toDouble(), 3.0);
        const QColor shown = QImage::fromData(send("GET", "/photos/" + id + "/2/screen").body).pixelColor(500, 300);
        QVERIFY(shown.blue() > 100 && shown.red() < 30);
    }

    void controlsTheShow()
    {
        const QString a = add(Qt::darkRed, Qt::darkRed);
        const QString b = add(Qt::darkBlue, Qt::darkBlue);
        QCOMPARE(state()["current"].toString(), a);
        QCOMPARE(send("PUT", "/api/show", QJsonDocument(QJsonObject{{"current", b}, {"every", 5}}).toJson()).status, 200);
        QCOMPARE(send("PATCH", "/api/photos/" + a, R"({"rotating":false})").status, 200);
        QJsonObject now = state();
        QCOMPARE(now["current"].toString(), b);
        QCOMPARE(now["every"].toInt(), 5);
        QCOMPARE(now["photos"][0]["rotating"].toBool(), false);
        QCOMPARE(now["photos"][1]["rotating"].toBool(), true);

        QCOMPARE(send("PUT", "/api/show", R"({"every":7})").status, 400);
        QCOMPARE(send("PUT", "/api/show", R"({"current":"0123456789abcdef"})").status, 404);
        QCOMPARE(send("PUT", "/api/show", "[]").status, 400);
        QCOMPARE(send("PUT", "/api/show", R"({"shuffle":1})").status, 400);
        QCOMPARE(send("PUT", "/api/show", R"({"shuffle":false})").json()["shuffle"].toBool(true), false);
        now = state();

        // Everything survives a restart.
        m_service = std::make_unique<PhotoService>(m_dir->path());
        QVERIFY(m_service->listen(QHostAddress::LocalHost, 0));
        QCOMPARE(state(), now);
    }

    void deletes()
    {
        const QString a = add(Qt::darkRed, Qt::darkRed);
        const QString b = add(Qt::darkBlue, Qt::darkBlue);
        const Reply reply = send("DELETE", "/api/photos/" + a);
        QCOMPARE(reply.status, 200);
        QCOMPARE(reply.json()["photos"].toArray().size(), 1);
        QCOMPARE(reply.json()["current"].toString(), b);
        QCOMPARE(send("DELETE", "/api/photos/" + a).status, 404);
        QCOMPARE(send("GET", "/photos/" + a + "/1/screen").status, 404);
    }

    void anotherSiteCannotCommandIt()
    {
        const QString id = add(Qt::darkRed, Qt::darkRed);
        const QByteArray own = "http://127.0.0.1:" + QByteArray::number(m_service->port());
        QCOMPARE(send("DELETE", "/api/photos/" + id, {}, "https://example.com").status, 403);
        QCOMPARE(send("PUT", "/api/show", R"({"every":5})", "null").status, 403);
        QCOMPARE(send("POST", "/api/photos?name=x", jpeg(Qt::red, Qt::red), "http://example.com").status, 403);
        QCOMPARE(send("GET", "/api/state", {}, {}, "evil.example.com").status, 403); // DNS rebinding
        QCOMPARE(state()["photos"].toArray().size(), 1);
        QCOMPARE(state()["every"].toInt(), 30);
        QCOMPARE(send("PUT", "/api/show", R"({"every":5})", own).status, 200);
    }

    // ---- The clock's side

    std::unique_ptr<Photos> client()
    {
        qputenv("ESPRESSO_PHOTOS", QFile::encodeName(m_dir->path()));
        qputenv("ESPRESSO_PHOTOS_URL", "http://127.0.0.1:" + QByteArray::number(m_service->port()));
        return std::make_unique<Photos>();
    }

    void theClockFollowsTheLibrary()
    {
        const QString a = add(Qt::darkRed, Qt::darkRed);
        const auto photos = client();
        QTest::qWait(100);
        QCOMPARE(photos->status(), Photos::Loading); // nothing is asked for while it is off
        photos->setActive(true);
        QTRY_COMPARE(photos->count(), 1);
        QCOMPARE(photos->status(), Photos::Ready);
        QCOMPARE(photos->current(), a);
        QVERIFY(!photos->next().isValid()); // there is no other photo
        QVERIFY(QFile::exists(photos->photo(a)["screen"].toString()));
        QVERIFY(QFile::exists(photos->data(photos->index(0), Photos::ThumbRole).toString()));

        // Uploads from a phone show up on their own, without a new grid.
        QSignalSpy resets(photos.get(), &Photos::modelReset);
        QSignalSpy inserted(photos.get(), &Photos::rowsInserted);
        QCOMPARE(send("POST", "/api/photos?name=b&n=1&of=3", jpeg(Qt::darkBlue, Qt::darkBlue)).status, 201);
        QTRY_COMPARE(photos->count(), 2);
        QTRY_COMPARE(photos->receiving(), 1);
        QCOMPARE(photos->receivingOf(), 3);
        QVERIFY(photos->next().isValid());
        QCOMPARE(inserted.size(), 1);

        QSignalSpy removed(photos.get(), &Photos::rowsRemoved);
        QCOMPARE(send("DELETE", "/api/photos/" + a).status, 200);
        QTRY_COMPARE(photos->count(), 1);
        QCOMPARE(removed.size(), 1);
        QCOMPARE(resets.size(), 0);
        QVERIFY(photos->photo(a).isEmpty());
        QVERIFY(photos->current() != a);

        photos->setActive(false);
        add(Qt::darkGreen, Qt::darkGreen);
        QTest::qWait(300);
        QCOMPARE(photos->count(), 1); // off again
    }

    void theClockChangesTheLibrary()
    {
        const QString a = add(Qt::darkRed, Qt::darkRed);
        const QString b = add(Qt::darkBlue, Qt::darkBlue);
        const auto photos = client();
        photos->setActive(true);
        QTRY_COMPARE(photos->count(), 2);
        photos->show(b);
        QTRY_COMPARE(photos->current(), b);
        photos->setRotating(a, false);
        QTRY_COMPARE(photos->rotating(), 1);
        photos->setEvery(1440);
        QTRY_COMPARE(photos->every(), 1440);
        photos->setShuffle(false);
        QTRY_COMPARE(photos->shuffle(), false);
        QCOMPARE(state()["every"].toInt(), 1440);
        photos->remove(b);
        QTRY_COMPARE(photos->count(), 1);
        QCOMPARE(photos->current(), a);

        QSignalSpy failed(photos.get(), &Photos::failed);
        photos->show(b); // it is gone
        QVERIFY(failed.wait());
        QCOMPARE(photos->status(), Photos::Ready); // refused, but the service is there
    }

    void theClockWaitsForTheService()
    {
        const quint16 port = m_service->port();
        const auto photos = client();
        m_service.reset();
        photos->setActive(true);
        QTRY_COMPARE(photos->status(), Photos::Offline);
        m_service = std::make_unique<PhotoService>(m_dir->path());
        QVERIFY(m_service->listen(QHostAddress::LocalHost, port));
        QTRY_COMPARE(photos->status(), Photos::Ready);
    }

    void trustedNames()
    {
        for (const char *host : {"reloj.local", "192.168.1.5", "192.168.1.5:8080", "localhost:8080", "[fe80::1]:80", "reloj", "reloj.lan"})
            QVERIFY2(PhotoService::isTrusted(host, QByteArray("http://") + host), host);
        for (const char *host : {"", "example.com", "reloj.local.example.com", "192.168.1.5.example.com"})
            QVERIFY2(!PhotoService::isTrusted(host, {}), host);
        QVERIFY(!PhotoService::isTrusted("192.168.1.5", "http://192.168.1.6"));
    }
};

QTEST_GUILESS_MAIN(TestPhotos)
#include "tst_photos.moc"
