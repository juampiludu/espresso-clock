// SPDX-License-Identifier: MIT
// The slideshow's rules, and the photo service over real HTTP requests.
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
        show.off = {"b"};
        show.show("a", kNoon);
        QVERIFY(show.save(dir.path()));
        const Slideshow read = Slideshow::load(dir.path());
        QCOMPARE(read.current, "a");
        QCOMPARE(read.since, kNoon);
        QCOMPARE(read.every, 1440);
        QCOMPARE(read.off, show.off);
        QCOMPARE(read.round, show.round);
    }

    // ---- Service

    void servesThePage()
    {
        const QList<std::pair<QString, QByteArray>> files{{"/", "text/html"}, {"/app.js", "text/javascript"},
            {"/style.css", "text/css"}, {"/icon.svg", "image/svg+xml"}, {"/outfit.ttf", "font/ttf"}};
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
