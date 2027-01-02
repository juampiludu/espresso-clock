// SPDX-License-Identifier: MIT
// The slideshow's rules, the photo service over real HTTP requests, and the
// clock's model of the library (Photos) against that service.
#include "photobackup.h"
#include "photos.h"
#include "photoservice.h"

#include <QBuffer>
#include <QDir>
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

#include <unistd.h>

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

    void skipsToTheNextPhoto()
    {
        const QString a = add(Qt::darkRed, Qt::darkRed);
        QCOMPARE(send("POST", "/api/show/next").json()["current"].toString(), a); // no other one
        const QString b = add(Qt::darkBlue, Qt::darkBlue);
        const QString c = add(Qt::darkGreen, Qt::darkGreen);
        QCOMPARE(send("PATCH", "/api/photos/" + b, R"({"rotating":false})").status, 200);
        QCOMPARE(send("POST", "/api/show/next").json()["current"].toString(), c); // b is out
        QCOMPARE(send("POST", "/api/show/next").json()["current"].toString(), a);
        QCOMPARE(send("POST", "/api/show/next", {}, "https://example.com").status, 403);
        QCOMPARE(state()["current"].toString(), a);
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

    // ---- The calendar's events

    void keepsTheEvents()
    {
        const auto event = [](const QString &title, int days, const char *more = "") {
            return QStringLiteral(R"({"kind": "event", "title": "%1", "date": "%2", "repeat": "never"%3})")
                .arg(title, QDate::currentDate().addDays(days).toString(Qt::ISODate), QLatin1String(more)).toUtf8();
        };
        const auto titles = [this] {
            QStringList list;
            for (const QJsonValue &e : send("GET", "/api/events").json()["events"].toArray())
                list.append(e["title"].toString() + (e["next"].isString() ? "" : " (over)"));
            return list;
        };
        QCOMPARE(titles(), QStringList());
        QCOMPARE(send("POST", "/api/events", event("Later", 5)).status, 201);
        QCOMPARE(send("POST", "/api/events", event("Long ago", -9)).status, 201);
        QCOMPARE(send("POST", "/api/events", event("Past", -2)).status, 201);
        const Reply added = send("POST", "/api/events", event("Soon", 1, R"(, "time": "15:30", "notify": 10)"));
        QCOMPARE(added.status, 201);
        QCOMPARE(titles(), (QStringList{"Soon", "Later", "Past (over)", "Long ago (over)"}));

        const QJsonObject soon = added.json()["events"].toArray().at(0).toObject();
        const QString path = "/api/events/" + soon["id"].toString();
        QCOMPARE(soon["time"].toString(), "15:30");
        QCOMPARE(send("PUT", path, event("Changed", 9)).status, 200);
        QCOMPARE(titles().at(1), "Changed");
        QCOMPARE(send("PUT", path, event("  ", 9)).json()["error"].toString(), "title");
        QCOMPARE(send("PUT", "/api/events/none", event("x", 1)).status, 404);
        QCOMPARE(send("POST", "/api/events", "[]").status, 400);
        QCOMPARE(send("DELETE", path).status, 200);
        QCOMPARE(send("DELETE", path).status, 404);
        QCOMPARE(titles(), (QStringList{"Later", "Past (over)", "Long ago (over)"}));
        QCOMPARE(send("POST", "/api/events", event("x", 1), "http://evil.example").status, 403);
        QCOMPARE(send("GET", "/api/events", {}, {}, "evil.example").status, 403);

        // On disk: another start has them.
        m_service = std::make_unique<PhotoService>(m_dir->path());
        QVERIFY(m_service->listen(QHostAddress::LocalHost, 0));
        QCOMPARE(titles().size(), 3);
    }

    void eventsAreThrownAwayAfterAYear()
    {
        const auto event = [](const char *id, int days, AgendaEvent::Repeat repeat) {
            AgendaEvent e;
            e.id = e.title = QLatin1String(id);
            e.date = QDate::currentDate().addYears(-1).addDays(days);
            e.repeat = repeat;
            return e;
        };
        QFile file(AgendaFile::path(m_dir->path()));
        QVERIFY(file.open(QIODevice::WriteOnly));
        file.write(AgendaFile::serialize({event("old", -1, AgendaEvent::Never), event("a year", 0, AgendaEvent::Never),
                                          event("monthly", -400, AgendaEvent::Monthly)}));
        file.close();
        m_service = std::make_unique<PhotoService>(m_dir->path());
        QVERIFY(m_service->listen(QHostAddress::LocalHost, 0));
        const auto titles = [](const Reply &reply) {
            QStringList list;
            for (const QJsonValue &e : reply.json()["events"].toArray())
                list.append(e["title"].toString());
            return list;
        };
        // Not at the start, where the date may be wrong: with the next change.
        QCOMPARE(titles(send("GET", "/api/events")).size(), 3);
        QJsonObject added = event("new", 365, AgendaEvent::Never).toJson();
        QCOMPARE(titles(send("POST", "/api/events", QJsonDocument(added).toJson())).contains("old"), false);
        QCOMPARE(titles(send("GET", "/api/events")).size(), 3);
        // One that would not last is refused, instead of vanishing.
        added["date"] = QDate::currentDate().addYears(-2).toString(Qt::ISODate);
        QCOMPARE(send("POST", "/api/events", QJsonDocument(added).toJson()).json()["error"].toString(), "old");
    }

    void theCardKeepsTheEvents()
    {
        QTemporaryDir card;
        const QByteArray event = R"({"kind": "birthday", "title": "Ana", "date": "1990-05-20", "notify": 0})";
        const auto restart = [&](const QString &library) {
            m_service = std::make_unique<PhotoService>(library, card.path());
            QVERIFY(m_service->listen(QHostAddress::LocalHost, 0));
        };
        const QString copy = AgendaFile::path(card.path());
        restart(m_dir->path());
        QCOMPARE(send("POST", "/api/events", event).status, 201);
        QTRY_VERIFY(QFile::exists(copy));
        // A new installation: they come back, and the empty library does not
        // empty the card.
        QTemporaryDir fresh;
        restart(fresh.path());
        QCOMPARE(send("GET", "/api/events").json()["events"].toArray().size(), 1);
        QTRY_COMPARE(state()["card"].toObject()["state"].toString(), "ok");
        QFile file(copy);
        QVERIFY(file.open(QIODevice::ReadOnly));
        QCOMPARE(AgendaFile::parse(file.readAll()).size(), 1);
        m_service.reset();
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

    // ---- The copy on the microSD

    QString card() const { return m_dir->filePath("card"); }
    // Another library with the same card, as after a new installation; or the
    // same one again, as after a reboot.
    void start(const QString &library)
    {
        m_network.clearConnectionCache();
        m_service.reset();
        m_service = std::make_unique<PhotoService>(m_dir->filePath(library), card());
        QVERIFY(m_service->listen(QHostAddress::LocalHost, 0));
    }
    QJsonObject cardState() { return state()["card"].toObject(); }
    bool isCopied(const QString &library, const QString &id)
    {
        const QDir a(m_dir->filePath(library) + '/' + id), b(card() + '/' + id);
        if (a.entryList(QDir::Files).size() != 5 || a.entryList(QDir::Files) != b.entryList(QDir::Files))
            return false;
        for (const QString &name : a.entryList(QDir::Files)) {
            QFile x(a.filePath(name)), y(b.filePath(name));
            if (!x.open(QIODevice::ReadOnly) || !y.open(QIODevice::ReadOnly) || x.readAll() != y.readAll())
                return false;
        }
        return true;
    }

    void theCardFollowsTheLibrary()
    {
        QDir().mkpath(card());
        start("a");
        QTRY_COMPARE(cardState()["state"].toString(), "ok");
        const QString red = add(Qt::darkRed, Qt::darkBlue);
        const QString blue = add(Qt::darkBlue, Qt::darkBlue);
        QTRY_VERIFY(isCopied("a", red) && isCopied("a", blue));
        QTRY_COMPARE(cardState()["state"].toString(), "ok");
        QVERIFY(cardState()["free"].toDouble() > 0);

        QCOMPARE(send("PATCH", "/api/photos/" + red, R"({"crop":{"x":1,"y":0.5,"zoom":2}})").status, 200);
        QTRY_VERIFY(isCopied("a", red)); // the new revision, and only that one
        QCOMPARE(send("PUT", "/api/show", R"({"every":1440})").status, 200);
        QTRY_COMPARE(Slideshow::load(card()).every, 1440);
        QCOMPARE(send("DELETE", "/api/photos/" + red).status, 200);
        QTRY_VERIFY(!QDir(card() + '/' + red).exists());
        QVERIFY(isCopied("a", blue));
        QTRY_COMPARE(cardState()["state"].toString(), "ok");
        QCOMPARE(cardState()["restorable"].toInt(), 0);
    }

    void changesDuringACopyAreCopiedToo()
    {
        QDir().mkpath(card());
        start("a");
        const QString id = add(Qt::darkRed, Qt::darkBlue);
        // Two changes at once: the second one lands while the first is being
        // copied. The last one must win on the card too.
        const auto both = [this](const QByteArray &verb, const QString &path, const QByteArray &a, const QByteArray &b) {
            QNetworkRequest request(QUrl(QStringLiteral("http://127.0.0.1:%1%2").arg(m_service->port()).arg(path)));
            request.setHeader(QNetworkRequest::ContentTypeHeader, "application/json");
            std::unique_ptr<QNetworkReply> first(m_network.sendCustomRequest(request, verb, a));
            std::unique_ptr<QNetworkReply> second(m_network.sendCustomRequest(request, verb, b));
            QTRY_VERIFY(first->isFinished() && second->isFinished());
        };
        for (int i = 0; i < 25; ++i) {
            both("PUT", "/api/show", R"({"every":5})", R"({"every":60})");
            QTRY_COMPARE(cardState()["state"].toString(), "ok");
            QCOMPARE(Slideshow::load(card()).every, state()["every"].toInt());
            if (i % 5 > 0)
                continue;
            const QByteArray zoom = QByteArray::number(1 + i / 25.0);
            both("PATCH", "/api/photos/" + id, R"({"crop":{"x":0,"y":0,"zoom":)" + zoom + "}}",
                 R"({"crop":{"x":1,"y":0,"zoom":)" + zoom + "}}");
            QTRY_COMPARE(cardState()["state"].toString(), "ok");
            QVERIFY(isCopied("a", id));
        }
    }

    void withoutACardNothingIsWritten()
    {
        start("a");
        const QString id = add(Qt::darkRed, Qt::darkRed);
        QTest::qWait(200);
        QCOMPARE(cardState()["state"].toString(), "none");
        QVERIFY(!QDir(card()).exists());

        // It comes later, with a photo that was deleted in the meantime.
        QDir().mkpath(card());
        start("a");
        QTRY_VERIFY(isCopied("a", id));
        QTRY_COMPARE(cardState()["state"].toString(), "ok");
        QVERIFY(QDir().rename(card(), card() + "-out"));
        QCOMPARE(send("DELETE", "/api/photos/" + id).status, 200);
        QTRY_COMPARE(cardState()["state"].toString(), "none");
        QVERIFY(QDir().rename(card() + "-out", card()));
        start("a");
        QTRY_VERIFY(!QDir(card() + '/' + id).exists());
        QTRY_COMPARE(cardState()["state"].toString(), "ok");
        QCOMPARE(cardState()["restorable"].toInt(), 0);
    }

    void aNewInstallationBringsEverythingBack()
    {
        QDir().mkpath(card());
        start("a");
        const QString red = add(Qt::darkRed, Qt::darkBlue);
        const QString blue = add(Qt::darkBlue, Qt::darkBlue);
        QCOMPARE(send("PATCH", "/api/photos/" + red, R"({"rotating":false,"crop":{"x":1,"y":0.5,"zoom":2}})").status, 200);
        QCOMPARE(send("PUT", "/api/show", R"({"every":60,"shuffle":false})").status, 200);
        QTRY_VERIFY(isCopied("a", red) && isCopied("a", blue));
        QTRY_COMPARE(Slideshow::load(card()).every, 60);
        QTRY_COMPARE(cardState()["state"].toString(), "ok");
        const QJsonArray before = state()["photos"].toArray();

        // The library is empty, and that must not empty the card. A photo sent
        // before anyone answers must not touch the old settings either.
        start("b");
        QTRY_COMPARE(cardState()["restorable"].toInt(), 2);
        QTRY_COMPARE(cardState()["state"].toString(), "ok");
        QVERIFY(QDir(card() + '/' + red).exists() && QDir(card() + '/' + blue).exists());
        QCOMPARE(Slideshow::load(card()).every, 60);

        QCOMPARE(send("POST", "/api/card/restore").status, 200);
        QTRY_COMPARE(state()["photos"].toArray(), before); // also the order, the crop and the rotation
        QTRY_COMPARE(cardState()["state"].toString(), "ok");
        QCOMPARE(state()["every"].toInt(), 60);
        QCOMPARE(state()["shuffle"].toBool(true), false);
        QVERIFY(isCopied("b", red) && isCopied("b", blue));
        QCOMPARE(cardState()["restorable"].toInt(), 0);
        QCOMPARE(send("POST", "/api/card/restore").status, 409);
    }

    void aPhotoBeforeRestoringKeepsTheOldOnes()
    {
        QDir().mkpath(card());
        start("a");
        const QString red = add(Qt::darkRed, Qt::darkRed);
        QCOMPARE(send("PUT", "/api/show", R"({"every":60})").status, 200);
        QTRY_COMPARE(Slideshow::load(card()).every, 60);
        start("b");
        const QString blue = add(Qt::darkBlue, Qt::darkBlue);
        QTRY_VERIFY(isCopied("b", blue));
        QTRY_COMPARE(cardState()["restorable"].toInt(), 1);
        QCOMPARE(Slideshow::load(card()).every, 60);

        // Start again without them: they are still on the card.
        QCOMPARE(send("POST", "/api/card/aside", {}, "http://example.com").status, 403);
        QCOMPARE(send("POST", "/api/card/aside").status, 200);
        QCOMPARE(cardState()["restorable"].toInt(), 0);
        QTRY_COMPARE(Slideshow::load(card()).every, 30);
        const QStringList old = QDir(card()).entryList({"old-*"}, QDir::Dirs);
        QCOMPARE(old.size(), 1);
        const QString aside = card() + '/' + old.constFirst();
        QVERIFY(PhotoStore(aside).photo(red));
        QCOMPARE(Slideshow::load(aside).every, 60);
        start("b");
        QTRY_COMPARE(cardState()["state"].toString(), "ok");
        QCOMPARE(cardState()["restorable"].toInt(), 0);
    }

    void damagedCopiesAreNotOffered()
    {
        QDir().mkpath(card());
        start("a");
        const QString red = add(Qt::darkRed, Qt::darkRed);
        const QString blue = add(Qt::darkBlue, Qt::darkBlue);
        QTRY_VERIFY(isCopied("a", red) && isCopied("a", blue));
        QVERIFY(QFile::resize(card() + '/' + red + "/screen.1.jpg", 0));
        QTRY_COMPARE(cardState()["state"].toString(), "ok");
        start("b");
        QTRY_COMPARE(cardState()["restorable"].toInt(), 1);
        start("a"); // the library still has it: the copy is made again
        QTRY_VERIFY(isCopied("a", red));
    }

    void aCardThatCannotBeWrittenIsReported()
    {
        if (::geteuid() == 0)
            QSKIP("root can write everywhere");
        QDir().mkpath(card());
        start("a");
        QTRY_COMPARE(cardState()["state"].toString(), "ok");
        QVERIFY(QFile::setPermissions(card(), QFile::ReadOwner | QFile::ExeOwner));
        const QString id = add(Qt::darkRed, Qt::darkRed);
        QCOMPARE(state()["photos"].toArray().size(), 1); // the clock has it all the same
        QTRY_COMPARE(cardState()["state"].toString(), "failed");
        QVERIFY(QFile::setPermissions(card(), QFile::ReadOwner | QFile::WriteOwner | QFile::ExeOwner));
        QCOMPARE(send("PUT", "/api/show", R"({"every":5})").status, 200); // the next change tries again
        QTRY_VERIFY(isCopied("a", id));
        QTRY_COMPARE(cardState()["state"].toString(), "ok");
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

    void theClockSeesTheCard()
    {
        QDir().mkpath(card());
        start("a");
        const QString id = add(Qt::darkRed, Qt::darkRed);
        QTRY_VERIFY(isCopied("a", id));
        QTRY_COMPARE(cardState()["state"].toString(), "ok");
        start("b");
        qputenv("ESPRESSO_PHOTOS", QFile::encodeName(m_dir->filePath("b")));
        qputenv("ESPRESSO_PHOTOS_URL", "http://127.0.0.1:" + QByteArray::number(m_service->port()));
        Photos photos;
        photos.setActive(true);
        QTRY_COMPARE(photos.restorable(), 1);
        QTRY_COMPARE(photos.cardState(), Photos::CardReady);
        QVERIFY(photos.cardFree() > 0);
        photos.restoreCard();
        QTRY_COMPARE(photos.count(), 1);
        QTRY_COMPARE(photos.cardState(), Photos::CardReady);
        QCOMPARE(photos.restorable(), 0);
        QCOMPARE(photos.restoring(), 0);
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
