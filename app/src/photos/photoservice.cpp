// SPDX-License-Identifier: MIT
#include "photoservice.h"

#include "palettetable.h"

#include <QDir>
#include <QFile>
#include <QHostAddress>
#include <QHttpServerConfiguration>
#include <QJsonArray>
#include <QJsonDocument>
#include <QJsonObject>
#include <QTcpServer>
#include <QUrl>
#include <QUrlQuery>
#include <QtConcurrentRun>

#include <algorithm>
#include <optional>

using Method = QHttpServerRequest::Method;
using Status = QHttpServerResponse::StatusCode;

namespace {
QHttpServerResponse failure(Status status, const char *error)
{
    return {QJsonObject{{QStringLiteral("error"), QLatin1String(error)}}, status};
}

QFuture<QHttpServerResponse> ready(QHttpServerResponse &&response)
{
    return QtFuture::makeReadyValueFuture(std::move(response));
}

// Set when the request must not be served.
std::optional<QHttpServerResponse> refuse(const QHttpServerRequest &request)
{
    if (PhotoService::isTrusted(request.value("Host"), request.value("Origin")))
        return {};
    return failure(Status::Forbidden, "foreign");
}

std::optional<QJsonObject> jsonBody(const QHttpServerRequest &request)
{
    const QJsonDocument document = QJsonDocument::fromJson(request.body());
    return document.isObject() ? std::optional(document.object()) : std::nullopt;
}

QHttpServerResponse resource(const char *name, const char *type)
{
    QFile file(QStringLiteral(":/web/") + QLatin1String(name));
    if (!file.open(QIODevice::ReadOnly))
        return Status::NotFound;
    return {type, file.readAll()};
}
} // namespace

PhotoService::PhotoService(const QString &library, QObject *parent)
    : QObject(parent), m_library(library), m_store(library), m_photos(m_store.photos()),
      m_show(Slideshow::load(library))
{
    QDir().mkpath(library);
    m_worker.setMaxThreadCount(1);
    m_worker.setThreadPriority(QThread::LowestPriority);
    m_timer.setSingleShot(true);
    m_timer.setTimerType(Qt::VeryCoarseTimer);
    connect(&m_timer, &QTimer::timeout, this, &PhotoService::rotateIfDue);
    m_receivingTimeout.setSingleShot(true);
    m_receivingTimeout.setInterval(30'000);
    connect(&m_receivingTimeout, &QTimer::timeout, this, [this] { setReceiving(0, 0); });

    QHttpServerConfiguration configuration;
    configuration.setMaximumBodySize(kMaxUpload);
    m_server.setConfiguration(configuration);
    addRoutes();
    reload();
}

PhotoService::~PhotoService()
{
    m_worker.waitForDone();
}

bool PhotoService::listen(const QHostAddress &address, quint16 port)
{
    auto tcp = std::make_unique<QTcpServer>();
    if (!tcp->listen(address, port) || !m_server.bind(tcp.get()))
        return false;
    m_tcp = tcp.release(); // m_server owns it now
    return true;
}

quint16 PhotoService::port() const
{
    return m_tcp ? m_tcp->serverPort() : 0;
}

bool PhotoService::isTrusted(const QByteArray &host, const QByteArray &origin)
{
    const QString name = QUrl(QStringLiteral("http://") + QString::fromLatin1(host)).host();
    if (name.isEmpty())
        return false;
    // An address, or a name that only a home network resolves.
    const bool local = !QHostAddress(name).isNull() || !name.contains(QLatin1Char('.'))
                       || name.endsWith(QLatin1String(".local")) || name.endsWith(QLatin1String(".lan"));
    return local && (origin.isEmpty() || origin == "http://" + host);
}

void PhotoService::addRoutes()
{
    const auto page = [this](const char *path, const char *name, const char *type) {
        m_server.route(QLatin1String(path), Method::Get, this, [name, type](const QHttpServerRequest &request) {
            auto refused = refuse(request);
            return refused ? std::move(*refused) : resource(name, type);
        });
    };
    page("/", "index.html", "text/html; charset=utf-8");
    page("/app.js", "app.js", "text/javascript; charset=utf-8");
    page("/style.css", "style.css", "text/css; charset=utf-8");
    page("/icon.svg", "icon.svg", "image/svg+xml");
    page("/outfit.ttf", "outfit.ttf", "font/ttf");
    page("/heic.js", "heic.js", "text/javascript; charset=utf-8");
    page("/libheif-1.23.7/libheif.js", "libheif/libheif.js", "text/javascript; charset=utf-8");
    page("/libheif-1.23.7/libheif.wasm", "libheif/libheif.wasm", "application/wasm");

    m_server.route(QStringLiteral("/api/state"), Method::Get, this, [this](const QHttpServerRequest &request) {
        auto refused = refuse(request);
        return refused ? std::move(*refused) : state();
    });
    m_server.route(QStringLiteral("/api/show"), Method::Put, this, [this](const QHttpServerRequest &request) {
        auto refused = refuse(request);
        return refused ? std::move(*refused) : setShow(request);
    });
    m_server.route(QStringLiteral("/api/photos"), Method::Post, this, [this](const QHttpServerRequest &request) {
        auto refused = refuse(request);
        return refused ? ready(std::move(*refused)) : upload(request);
    });
    m_server.route(QStringLiteral("/api/photos/<arg>"), Method::Patch, this,
                   [this](const QString &id, const QHttpServerRequest &request) {
                       auto refused = refuse(request);
                       return refused ? ready(std::move(*refused)) : edit(id, request);
                   });
    m_server.route(QStringLiteral("/api/photos/<arg>"), Method::Delete, this,
                   [this](const QString &id, const QHttpServerRequest &request) {
                       if (auto refused = refuse(request))
                           return ready(std::move(*refused));
                       if (!has(id))
                           return ready(failure(Status::NotFound, "missing"));
                       return changeLibrary([store = m_store, id]() mutable { return store.remove(id); });
                   });
    m_server.route(QStringLiteral("/photos/<arg>/<arg>/<arg>"), Method::Get, this,
                   [this](const QString &id, int rev, const QString &kind, const QHttpServerRequest &request) {
                       auto refused = refuse(request);
                       return refused ? std::move(*refused) : picture(id, rev, kind);
                   });

    m_server.addAfterRequestHandler(this, [](const QHttpServerRequest &request, QHttpServerResponse &response) {
        QHttpHeaders headers = response.headers();
        // The address of a picture has its revision in it, and libheif's its
        // version: what is there never changes.
        const QString path = request.url().path();
        const bool isFixed = path.startsWith(QLatin1String("/photos/")) || path.startsWith(QLatin1String("/libheif-"));
        headers.append(QHttpHeaders::WellKnownHeader::CacheControl,
                       isFixed && response.statusCode() == Status::Ok ? "private, max-age=31536000, immutable"
                                                                        : "no-store");
        headers.append(QHttpHeaders::WellKnownHeader::XContentTypeOptions, "nosniff");
        // Nothing from outside runs in our page, and no other page embeds it.
        // wasm-unsafe-eval: our own WebAssembly (libheif), not eval().
        headers.append(QHttpHeaders::WellKnownHeader::ContentSecurityPolicy,
                       "default-src 'self'; script-src 'self' 'wasm-unsafe-eval'; img-src 'self' blob:; frame-ancestors 'none'");
        headers.append("Cross-Origin-Resource-Policy", "same-origin");
        response.setHeaders(std::move(headers));
    });
}

QFuture<QHttpServerResponse> PhotoService::upload(const QHttpServerRequest &request)
{
    if (m_photos.size() >= PhotoStore::kMaxPhotos)
        return ready(failure(Status::InsufficientStorage, "full"));
    // The name is only a label, never a path.
    const QUrlQuery query(request.url());
    const QString name = query.queryItemValue(QStringLiteral("name"), QUrl::FullyDecoded).left(120);
    const int of = std::clamp(query.queryItemValue(QStringLiteral("of")).toInt(), 1, 9999);
    const int number = std::clamp(query.queryItemValue(QStringLiteral("n")).toInt(), 1, of);
    setReceiving(number, of);
    return QtConcurrent::run(&m_worker,
                             [store = m_store, file = request.body(), name]() mutable { return store.add(file, name); })
        .then(this, [this, last = number == of](const std::optional<PhotoStore::Photo> &photo) {
            if (last)
                setReceiving(0, 0);
            if (!photo)
                return failure(Status::UnprocessableEntity, "unreadable");
            reload();
            return Response(describe(*photo), Status::Created);
        });
}

QFuture<QHttpServerResponse> PhotoService::edit(const QString &id, const QHttpServerRequest &request)
{
    if (!has(id))
        return ready(failure(Status::NotFound, "missing"));
    const auto json = jsonBody(request);
    if (!json)
        return ready(failure(Status::BadRequest, "json"));

    if (const QJsonValue rotating = (*json)[QStringLiteral("rotating")]; rotating.isBool()) {
        m_show.off.removeAll(id);
        if (!rotating.toBool())
            m_show.off.append(id);
        saveShow();
    }
    const QJsonValue crop = (*json)[QStringLiteral("crop")];
    if (!crop.isObject())
        return ready(state());
    const PhotoRender::Crop wanted{crop[QStringLiteral("x")].toDouble(0.5), crop[QStringLiteral("y")].toDouble(0.5),
                                   crop[QStringLiteral("zoom")].toDouble(1)};
    return changeLibrary([store = m_store, id, wanted]() mutable { return store.setCrop(id, wanted); });
}

QFuture<QHttpServerResponse> PhotoService::changeLibrary(const Change &change)
{
    return QtConcurrent::run(&m_worker, change).then(this, [this](bool done) {
        reload();
        return done ? state() : failure(Status::InternalServerError, "write");
    });
}

QHttpServerResponse PhotoService::setShow(const QHttpServerRequest &request)
{
    const auto json = jsonBody(request);
    if (!json)
        return failure(Status::BadRequest, "json");
    const QJsonValue every = (*json)[QStringLiteral("every")];
    const QJsonValue current = (*json)[QStringLiteral("current")];
    const QJsonValue shuffle = (*json)[QStringLiteral("shuffle")];
    if (!every.isUndefined() && !Slideshow::isInterval(every.toInt(-1)))
        return failure(Status::BadRequest, "every");
    if (!current.isUndefined() && !has(current.toString()))
        return failure(Status::NotFound, "missing");
    if (!shuffle.isUndefined() && !shuffle.isBool())
        return failure(Status::BadRequest, "shuffle");

    m_show.shuffle = shuffle.toBool(m_show.shuffle);
    const QDateTime now = QDateTime::currentDateTimeUtc();
    if (!every.isUndefined()) {
        m_show.every = every.toInt();
        m_show.since = now; // a whole interval from here, not a sudden change
    }
    if (!current.isUndefined())
        m_show.show(current.toString(), now);
    saveShow();
    return state();
}

QHttpServerResponse PhotoService::state() const
{
    QJsonArray photos;
    for (const PhotoStore::Photo &photo : m_photos)
        photos.append(describe(photo));
    QJsonObject json{{QStringLiteral("photos"), photos},
                     {QStringLiteral("current"), m_show.current},
                     {QStringLiteral("every"), m_show.every},
                     {QStringLiteral("shuffle"), m_show.shuffle},
                     {QStringLiteral("max"), PhotoStore::kMaxPhotos}};
    if (const QDateTime next = m_show.next(ids()); next.isValid())
        json[QStringLiteral("next")] = next.toString(Qt::ISODate);
    if (m_receiving.of > 0)
        json[QStringLiteral("receiving")] = QJsonObject{{QStringLiteral("number"), m_receiving.number},
                                                        {QStringLiteral("of"), m_receiving.of}};
    return json;
}

QJsonObject PhotoService::describe(const PhotoStore::Photo &photo) const
{
    const PaletteTable::Entry &palette = PaletteTable::all().at(PaletteTable::pick(photo.dominant));
    return {{QStringLiteral("id"), photo.id},
            {QStringLiteral("rev"), photo.rev},
            {QStringLiteral("name"), photo.name},
            {QStringLiteral("rotating"), !m_show.off.contains(photo.id)},
            {QStringLiteral("crop"), QJsonObject{{QStringLiteral("x"), photo.crop.x},
                                                 {QStringLiteral("y"), photo.crop.y},
                                                 {QStringLiteral("zoom"), photo.crop.zoom}}},
            {QStringLiteral("scrim"), photo.scrim},
            {QStringLiteral("accent"), palette.accent.name()},
            {QStringLiteral("onAccent"), palette.onAccent.name()},
            {QStringLiteral("deep"), palette.deep.name()}};
}

QHttpServerResponse PhotoService::picture(const QString &id, int rev, const QString &kind) const
{
    static const QHash<QString, PhotoStore::File> kinds{{QStringLiteral("source"), PhotoStore::Source},
                                                        {QStringLiteral("screen"), PhotoStore::Screen},
                                                        {QStringLiteral("thumb"), PhotoStore::Thumb},
                                                        {QStringLiteral("frost"), PhotoStore::Frost}};
    const auto photo = std::find_if(m_photos.begin(), m_photos.end(), [&](const auto &p) { return p.id == id; });
    if (photo == m_photos.end() || photo->rev != rev || !kinds.contains(kind))
        return Status::NotFound;
    QFile file(m_store.path(*photo, kinds[kind]));
    if (!file.open(QIODevice::ReadOnly))
        return Status::NotFound;
    return {kinds[kind] == PhotoStore::Frost ? "image/png" : "image/jpeg", file.readAll()};
}

bool PhotoService::has(const QString &id) const
{
    return std::any_of(m_photos.begin(), m_photos.end(), [&](const auto &p) { return p.id == id; });
}

QStringList PhotoService::ids() const
{
    QStringList list;
    for (const PhotoStore::Photo &photo : m_photos)
        list.append(photo.id);
    return list;
}

void PhotoService::reload()
{
    m_photos = m_store.photos();
    m_show.reconcile(ids(), QDateTime::currentDateTimeUtc());
    saveShow();
}

void PhotoService::saveShow()
{
    if (!m_show.save(m_library))
        qWarning("could not write %s/show.json", qPrintable(m_library));
    const qint64 left = m_show.remaining(QDateTime::currentDateTimeUtc());
    if (left < 0) {
        m_timer.stop();
        return;
    }
    // Look again at least every ten minutes: the timer counts running time,
    // and the date can jump (the tablet gets it from the network).
    m_timer.start(int(std::clamp<qint64>(left, 1000, 600'000)));
}

void PhotoService::rotateIfDue()
{
    const QDateTime now = QDateTime::currentDateTimeUtc();
    if (m_show.since > now) // the date was set back
        m_show.since = now;
    if (m_show.remaining(now) == 0)
        m_show.advance(ids(), now);
    saveShow();
}

void PhotoService::setReceiving(int number, int of)
{
    m_receiving = {number, of};
    if (of > 0)
        m_receivingTimeout.start();
    else
        m_receivingTimeout.stop();
    saveShow(); // tells whoever watches the library
}
