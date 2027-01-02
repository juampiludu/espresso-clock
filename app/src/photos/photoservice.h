// SPDX-License-Identifier: MIT
#pragma once

#include "agendaevent.h"
#include "photobackup.h"
#include "photostore.h"
#include "slideshow.h"

#include <QHttpServer>
#include <QObject>
#include <QThreadPool>
#include <QTimer>

#include <functional>

// The photo library and the calendar's events over HTTP, for the web page (phone
// or PC) and for the clock's own screen, and the only writer of both.
//
//   GET    /                          the web page
//   GET    /api/state                 photos, the current one, the interval
//   POST   /api/photos?name=x.jpg     body: a picture -> 201 and its entry;
//                                     &n=3&of=8: the third of a batch of eight
//   PATCH  /api/photos/<id>           {"crop":{x,y,zoom}} and/or {"rotating":bool}
//   DELETE /api/photos/<id>
//   PUT    /api/show                  {"current":id}, {"every":minutes}, {"shuffle":bool}
//   POST   /api/card/restore          brings back what only the microSD has
//   POST   /api/card/aside            or leaves it there, out of the way
//   GET    /api/events                the events, the next to come first
//   POST   /api/events                an event (see AgendaEvent) -> 201
//   PUT    /api/events/<id>           replaces it
//   DELETE /api/events/<id>
//          Each of these also throws away what was over for more than a year.
//          Not at the start: the tablet's date may be wrong until the network
//          corrects it, and a date in the future would take good events.
//   GET    /photos/<id>/<rev>/<kind>  kind: source, screen, thumb or frost
//
// The changes answer with the new state, or the new events. Every change, also the progress of an
// upload, rewrites show.json, so a program on the tablet can watch the library
// (inotify) and ask for the state only then. There is no password: anyone in the
// home network may use it (user, 2026-12-29). What is kept out is *other web
// pages* open in a browser of that network, see refuse().
//
// Pictures are processed one at a time on a low priority thread, so requests
// keep being answered and one photo is all there is in memory.
//
// Every photo is also copied to the microSD, if there is one, see PhotoBackup.
// The library never waits for the card: the copy is made afterwards, one photo
// at a time on the same thread, so uploads get their turn in between.
class PhotoService : public QObject
{
    Q_OBJECT

public:
    // The page sends 2048 px JPEGs, far below this.
    static constexpr qint64 kMaxUpload = 12 * 1024 * 1024;

    // `card`: the directory of the copy, see PhotoBackup. Looked for at the
    // start: systemd starts the service again when a card appears.
    explicit PhotoService(const QString &library, const QString &card = {}, QObject *parent = nullptr);
    ~PhotoService() override;

    bool listen(const QHostAddress &address, quint16 port);
    quint16 port() const;

    // Whether a request came from our own page or from a program, given its
    // Host and Origin headers. Browsers always send Origin with a change asked
    // for by another site. The Host check stops DNS rebinding: a public name
    // that is made to point to the tablet, which would pass as same-origin.
    static bool isTrusted(const QByteArray &host, const QByteArray &origin);

private:
    using Response = QHttpServerResponse;
    // A change to the library, run on the worker; false: it failed.
    using Change = std::function<bool()>;

    void addRoutes();
    QFuture<Response> upload(const QHttpServerRequest &request);
    QFuture<Response> edit(const QString &id, const QHttpServerRequest &request);
    // `done` runs after a change that worked, here.
    QFuture<Response> changeLibrary(const Change &change, const std::function<void()> &done);
    Response setShow(const QHttpServerRequest &request);
    Response showNext();
    Response state() const;

    Response addEvent(const QHttpServerRequest &request);
    Response changeEvent(const QString &id, const QHttpServerRequest &request);
    Response deleteEvent(const QString &id);
    Response saveEvents(const QList<AgendaEvent> &events, QHttpServerResponse::StatusCode status);
    // The events that are worth keeping.
    QList<AgendaEvent> keptEvents() const;
    QJsonObject describeEvents() const;
    QJsonObject describe(const PhotoStore::Photo &photo) const;
    Response picture(const QString &id, int rev, const QString &kind) const;

    bool has(const QString &id) const;
    QStringList ids() const;
    void reload();      // the library changed on disk
    void saveShow();    // the slideshow changed: write it, set the timer
    void rotateIfDue();
    void setReceiving(int number, int of); // 0, 0: nothing on its way

    Response restoreCard();
    Response setCardAside();
    void copyToCard(const QString &id);
    void copyShowToCard();
    void forgetOnCard(const QString &id); // the photo was deleted
    void nextCardStep();
    void setCardState(const QString &state);
    void saveDeleted() const;

    const QString m_library;
    const PhotoStore m_store;
    QList<PhotoStore::Photo> m_photos; // what m_store holds, without reading it again
    Slideshow m_show;
    QList<AgendaEvent> m_events;
    QThreadPool m_worker;
    QTimer m_timer;
    // The upload in progress: photo `number` of a batch of `of`. Forgotten
    // after a while: the phone may leave in the middle.
    struct { int number = 0; int of = 0; } m_receiving;
    QTimer m_receivingTimeout;

    // What is left to do on the card. After an error it waits for the next change.
    const PhotoBackup m_backup;
    QString m_cardState = QStringLiteral("none"); // ok, copying, restoring or failed
    qint64 m_cardFree = 0;
    QStringList m_restorable; // only on the card
    QStringList m_deleted;    // to delete from the card; kept in deleted.json
    QStringList m_toRestore;
    QStringList m_restoredOff; // of the photos on the card, those out of the rotation
    QStringList m_toCopy;
    bool m_copyShow = false;
    bool m_copyEvents = false;
    bool m_lookAtCard = true;
    bool m_cardBusy = false;
    bool m_restoreFailed = false;
    QHttpServer m_server;
    QTcpServer *m_tcp = nullptr;
};
