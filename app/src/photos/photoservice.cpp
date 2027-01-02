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
#include <QRandomGenerator>
#include <QSaveFile>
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

// Photos that were deleted while there was no card to delete them from.
QString deletedPath(const QString &library)
{
    return library + QStringLiteral("/deleted.json");
}

QHttpServerResponse resource(const char *name, const char *type)
{
    QFile file(QStringLiteral(":/web/") + QLatin1String(name));
    if (!file.open(QIODevice::ReadOnly))
        return Status::NotFound;
    return {type, file.readAll()};
}
} // namespace

PhotoService::PhotoService(const QString &library, const QString &card, QObject *parent)
    : QObject(parent), m_library(library), m_store(library), m_photos(m_store.photos()),
      m_show(Slideshow::load(library)), m_backup(library, card)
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

    QFile deleted(deletedPath(library));
    if (deleted.open(QIODevice::ReadOnly))
        for (const QJsonValue &id : QJsonDocument::fromJson(deleted.readAll()).array())
            m_deleted.append(id.toString());
    // A small file, and nobody can add an event before it is back.
    m_backup.restoreEvents();
    QFile events(AgendaFile::path(library));
    if (events.open(QIODevice::ReadOnly))
        m_events = AgendaFile::parse(events.readAll());
    m_toCopy = ids();
    m_copyShow = m_copyEvents = true;
    nextCardStep();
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
    page("/calendar.js", "calendar.js", "text/javascript; charset=utf-8");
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
    m_server.route(QStringLiteral("/api/show/next"), Method::Post, this, [this](const QHttpServerRequest &request) {
        auto refused = refuse(request);
        return refused ? std::move(*refused) : showNext();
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
                       return changeLibrary([store = m_store, id]() mutable { return store.remove(id); },
                                            [this, id] { forgetOnCard(id); });
                   });
    m_server.route(QStringLiteral("/api/card/restore"), Method::Post, this, [this](const QHttpServerRequest &request) {
        auto refused = refuse(request);
        return refused ? std::move(*refused) : restoreCard();
    });
    m_server.route(QStringLiteral("/api/card/aside"), Method::Post, this, [this](const QHttpServerRequest &request) {
        auto refused = refuse(request);
        return refused ? std::move(*refused) : setCardAside();
    });
    m_server.route(QStringLiteral("/api/events"), Method::Get, this, [this](const QHttpServerRequest &request) {
        auto refused = refuse(request);
        return refused ? std::move(*refused) : Response(describeEvents());
    });
    m_server.route(QStringLiteral("/api/events"), Method::Post, this, [this](const QHttpServerRequest &request) {
        auto refused = refuse(request);
        return refused ? std::move(*refused) : addEvent(request);
    });
    m_server.route(QStringLiteral("/api/events/<arg>"), Method::Put, this,
                   [this](const QString &id, const QHttpServerRequest &request) {
                       auto refused = refuse(request);
                       return refused ? std::move(*refused) : changeEvent(id, request);
                   });
    m_server.route(QStringLiteral("/api/events/<arg>"), Method::Delete, this,
                   [this](const QString &id, const QHttpServerRequest &request) {
                       auto refused = refuse(request);
                       return refused ? std::move(*refused) : deleteEvent(id);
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
            copyToCard(photo->id);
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
        copyShowToCard();
    }
    const QJsonValue crop = (*json)[QStringLiteral("crop")];
    if (!crop.isObject())
        return ready(state());
    const PhotoRender::Crop wanted{crop[QStringLiteral("x")].toDouble(0.5), crop[QStringLiteral("y")].toDouble(0.5),
                                   crop[QStringLiteral("zoom")].toDouble(1)};
    return changeLibrary([store = m_store, id, wanted]() mutable { return store.setCrop(id, wanted); },
                         [this, id] { copyToCard(id); });
}

QFuture<QHttpServerResponse> PhotoService::changeLibrary(const Change &change, const std::function<void()> &done)
{
    return QtConcurrent::run(&m_worker, change).then(this, [this, done](bool changed) {
        reload();
        if (changed)
            done();
        return changed ? state() : failure(Status::InternalServerError, "write");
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
    if (!every.isUndefined() || !shuffle.isUndefined())
        copyShowToCard();
    return state();
}

// Without another photo in the rotation, the current one stays.
QHttpServerResponse PhotoService::showNext()
{
    m_show.advance(ids(), QDateTime::currentDateTimeUtc());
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
                     {QStringLiteral("max"), PhotoStore::kMaxPhotos},
                     {QStringLiteral("card"), QJsonObject{{QStringLiteral("state"), m_cardState},
                                                          {QStringLiteral("free"), m_cardFree},
                                                          {QStringLiteral("restorable"), m_restorable.size()},
                                                          {QStringLiteral("restoring"), m_toRestore.size()}}}};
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

// ---- The calendar's events ----------------------------------------------------

QHttpServerResponse PhotoService::addEvent(const QHttpServerRequest &request)
{
    const QList<AgendaEvent> events = keptEvents();
    if (events.size() >= AgendaEvent::kMaxEvents)
        return failure(Status::InsufficientStorage, "full");
    const auto json = jsonBody(request);
    QString wrong = QStringLiteral("json");
    auto event = json ? AgendaEvent::fromJson(*json, &wrong) : std::nullopt;
    if (!event)
        return failure(Status::BadRequest, qPrintable(wrong));
    if (event->isOld(QDate::currentDate()))
        return failure(Status::BadRequest, "old"); // the next change would take it
    event->id = QString::number(QRandomGenerator::global()->generate64(), 16).rightJustified(16, u'0');
    return saveEvents(events + QList{*event}, Status::Created);
}

QHttpServerResponse PhotoService::changeEvent(const QString &id, const QHttpServerRequest &request)
{
    QList<AgendaEvent> events = keptEvents();
    const auto old = std::find_if(events.begin(), events.end(), [&](const AgendaEvent &e) { return e.id == id; });
    if (old == events.end())
        return failure(Status::NotFound, "missing");
    const auto json = jsonBody(request);
    QString wrong = QStringLiteral("json");
    const auto event = json ? AgendaEvent::fromJson(*json, &wrong) : std::nullopt;
    if (!event)
        return failure(Status::BadRequest, qPrintable(wrong));
    if (event->isOld(QDate::currentDate()))
        return failure(Status::BadRequest, "old"); // the next change would take it
    *old = *event;
    old->id = id;
    return saveEvents(events, Status::Ok);
}

QHttpServerResponse PhotoService::deleteEvent(const QString &id)
{
    QList<AgendaEvent> events = keptEvents();
    if (events.removeIf([&](const AgendaEvent &e) { return e.id == id; }) == 0)
        return failure(Status::NotFound, "missing");
    return saveEvents(events, Status::Ok);
}

QList<AgendaEvent> PhotoService::keptEvents() const
{
    QList<AgendaEvent> events = m_events;
    events.removeIf([today = QDate::currentDate()](const AgendaEvent &e) { return e.isOld(today); });
    return events;
}

// Nothing changes here unless it is on the disk.
QHttpServerResponse PhotoService::saveEvents(const QList<AgendaEvent> &events, Status status)
{
    QSaveFile file(AgendaFile::path(m_library));
    const QByteArray json = AgendaFile::serialize(events);
    if (!file.open(QIODevice::WriteOnly) || file.write(json) != json.size() || !file.commit())
        return failure(Status::InternalServerError, "write");
    m_events = events;
    m_copyEvents = true;
    nextCardStep();
    return {describeEvents(), status};
}

// Each one with the next day it happens, without it if that is over: those go
// last, the latest first.
QJsonObject PhotoService::describeEvents() const
{
    const QDateTime now = QDateTime::currentDateTime();
    struct Entry { QDate next; const AgendaEvent *event; };
    QList<Entry> entries;
    for (const AgendaEvent &event : m_events) {
        QDate next = event.next(now.date());
        if (next == now.date() && !event.isAllDay() && event.time < now.time())
            next = event.next(next.addDays(1)); // today's is over
        entries.append({next, &event});
    }
    std::stable_sort(entries.begin(), entries.end(), [](const Entry &a, const Entry &b) {
        if (a.next.isValid() != b.next.isValid())
            return a.next.isValid();
        if (!a.next.isValid())
            return a.event->date > b.event->date;
        // A whole day before its hours: an invalid time compares as midnight.
        return a.next != b.next ? a.next < b.next : a.event->time < b.event->time;
    });
    QJsonArray events;
    for (const Entry &entry : entries) {
        QJsonObject json = entry.event->toJson();
        if (entry.next.isValid())
            json[QStringLiteral("next")] = entry.next.toString(Qt::ISODate);
        events.append(json);
    }
    return {{QStringLiteral("events"), events}, {QStringLiteral("max"), AgendaEvent::kMaxEvents}};
}

// ---- The copy on the microSD -------------------------------------------------

QHttpServerResponse PhotoService::restoreCard()
{
    if (m_restorable.isEmpty() || !m_toRestore.isEmpty())
        return failure(Status::Conflict, "nothing");
    const qsizetype room = PhotoStore::kMaxPhotos - m_photos.size();
    if (room <= 0)
        return failure(Status::InsufficientStorage, "full");
    // Into an empty library everything comes back, also how it was shown.
    const Slideshow saved = m_backup.show();
    if (m_photos.isEmpty()) {
        m_show.every = saved.every;
        m_show.shuffle = saved.shuffle;
    }
    m_restoreFailed = false;
    m_toRestore = m_restorable.first(std::min(room, m_restorable.size()));
    m_restoredOff = saved.off;
    setCardState(QStringLiteral("restoring"));
    nextCardStep();
    return state();
}

QHttpServerResponse PhotoService::setCardAside()
{
    if (m_restorable.isEmpty() || !m_toRestore.isEmpty())
        return failure(Status::Conflict, "nothing");
    // A few renames: not worth the worker.
    if (!m_backup.setAside(m_restorable, QDateTime::currentDateTimeUtc()))
        return failure(Status::InternalServerError, "write");
    m_restorable.clear();
    m_lookAtCard = true;
    copyShowToCard();
    return state();
}

void PhotoService::copyToCard(const QString &id)
{
    if (m_deleted.removeAll(id) > 0) // deleted once, and now it is back
        saveDeleted();
    if (!m_toCopy.contains(id))
        m_toCopy.append(id);
    copyShowToCard();
}

void PhotoService::copyShowToCard()
{
    m_copyShow = true;
    m_restoreFailed = false;
    nextCardStep();
}

void PhotoService::forgetOnCard(const QString &id)
{
    m_deleted.append(id);
    m_toCopy.removeAll(id);
    saveDeleted();
    copyShowToCard();
}

// One thing at a time: starts the next one, and comes back when it is done.
void PhotoService::nextCardStep()
{
    if (m_cardBusy)
        return;

    // Runs on the worker, which never touches this object: it answers with
    // what is left to do here, or with nothing when it failed. What it copies
    // is crossed off the list now and not at the end: if it changes again in
    // the meantime, it has to be copied again.
    using Finish = std::function<void()>;
    std::function<Finish()> step;
    std::function<void()> undo = [] {};
    QString working = QStringLiteral("copying");
    if (!m_deleted.isEmpty()) {
        step = [this, backup = m_backup, ids = m_deleted]() -> Finish {
            if (!backup.remove(ids))
                return {};
            return [this, ids] {
                m_deleted.removeIf([&](const QString &id) { return ids.contains(id); });
                saveDeleted();
                m_lookAtCard = true;
            };
        };
    } else if (!m_toRestore.isEmpty()) {
        working = QStringLiteral("restoring");
        step = [this, backup = m_backup, id = m_toRestore.constFirst()]() -> Finish {
            const bool restored = backup.restore(id);
            if (!restored && !backup.present())
                return {};
            return [this, id, restored] {
                m_restoreFailed = m_restoreFailed || !restored; // and on with the others
                m_toRestore.removeOne(id);
                if (m_restoredOff.contains(id) && !m_show.off.contains(id))
                    m_show.off.append(id);
                m_copyShow = m_lookAtCard = true;
                reload();
            };
        };
    } else if (!m_toCopy.isEmpty()) {
        const QString id = m_toCopy.takeFirst();
        undo = [this, id] {
            if (!m_toCopy.contains(id))
                m_toCopy.append(id);
        };
        step = [this, backup = m_backup, id]() -> Finish {
            if (!backup.update(id))
                return {};
            return [this] { m_lookAtCard = true; };
        };
    } else if (m_lookAtCard) {
        working = m_cardState; // nothing is written
        m_lookAtCard = false;
        step = [this, backup = m_backup]() -> Finish {
            if (!backup.present())
                return {};
            return [this, restorable = backup.restorable(), free = backup.bytesFree()] {
                m_cardFree = free;
                m_restorable = restorable;
                // Deleted or uploaded again since it looked.
                m_restorable.removeIf([this](const QString &id) { return m_deleted.contains(id) || has(id); });
            };
        };
    } else if (m_copyEvents) {
        m_copyEvents = false;
        undo = [this] { m_copyEvents = true; };
        step = [backup = m_backup]() -> Finish {
            if (!backup.updateEvents())
                return {};
            return [] {};
        };
    } else if (m_copyShow && m_restorable.isEmpty()) {
        // While something waits to be brought back, its settings wait too.
        m_copyShow = false;
        undo = [this] { m_copyShow = true; };
        step = [backup = m_backup]() -> Finish {
            if (!backup.updateShow())
                return {};
            return [] {};
        };
    } else {
        setCardState(m_restoreFailed ? QStringLiteral("failed") : QStringLiteral("ok"));
        return;
    }

    if (m_cardState != QLatin1String("none")) // not until it is known to be there
        setCardState(working);
    m_cardBusy = true;
    QtConcurrent::run(&m_worker, step).then(this, [this, undo](const Finish &finish) {
        m_cardBusy = false;
        if (finish) {
            finish();
            if (m_cardState == QLatin1String("none"))
                m_cardState = QStringLiteral("ok");
            nextCardStep();
            return;
        }
        undo();
        m_toRestore.clear();
        m_lookAtCard = true;
        const bool present = m_backup.present();
        if (!present)
            m_restorable.clear();
        setCardState(present ? QStringLiteral("failed") : QStringLiteral("none"));
    });
}

void PhotoService::setCardState(const QString &state)
{
    if (m_cardState == state)
        return;
    m_cardState = state;
    saveShow(); // tells whoever watches the library
}

void PhotoService::saveDeleted() const
{
    QSaveFile file(deletedPath(m_library));
    if (!file.open(QIODevice::WriteOnly) || file.write(QJsonDocument(QJsonArray::fromStringList(m_deleted)).toJson()) < 0
        || !file.commit())
        qWarning("could not write %s", qPrintable(deletedPath(m_library)));
}
