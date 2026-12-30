// SPDX-License-Identifier: MIT
#pragma once

#include "photostore.h"
#include "slideshow.h"

#include <QHttpServer>
#include <QObject>
#include <QThreadPool>
#include <QTimer>

#include <functional>

// The photo library over HTTP, for the web page (phone or PC) and for the
// clock's own screen, and the only writer of the library.
//
//   GET    /                          the web page
//   GET    /api/state                 photos, the current one, the interval
//   POST   /api/photos?name=x.jpg     body: a picture -> 201 and its entry;
//                                     &n=3&of=8: the third of a batch of eight
//   PATCH  /api/photos/<id>           {"crop":{x,y,zoom}} and/or {"rotating":bool}
//   DELETE /api/photos/<id>
//   PUT    /api/show                  {"current":id}, {"every":minutes}, {"shuffle":bool}
//   GET    /photos/<id>/<rev>/<kind>  kind: source, screen, thumb or frost
//
// The changes answer with the new state. Every change, also the progress of an
// upload, rewrites show.json, so a program on the tablet can watch the library
// (inotify) and ask for the state only then. There is no password: anyone in the
// home network may use it (user, 2026-12-29). What is kept out is *other web
// pages* open in a browser of that network, see refuse().
//
// Pictures are processed one at a time on a low priority thread, so requests
// keep being answered and one photo is all there is in memory.
class PhotoService : public QObject
{
    Q_OBJECT

public:
    // The page sends 2048 px JPEGs, far below this.
    static constexpr qint64 kMaxUpload = 12 * 1024 * 1024;

    explicit PhotoService(const QString &library, QObject *parent = nullptr);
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
    QFuture<Response> changeLibrary(const Change &change);
    Response setShow(const QHttpServerRequest &request);
    Response state() const;
    QJsonObject describe(const PhotoStore::Photo &photo) const;
    Response picture(const QString &id, int rev, const QString &kind) const;

    bool has(const QString &id) const;
    QStringList ids() const;
    void reload();      // the library changed on disk
    void saveShow();    // the slideshow changed: write it, set the timer
    void rotateIfDue();
    void setReceiving(int number, int of); // 0, 0: nothing on its way

    const QString m_library;
    const PhotoStore m_store;
    QList<PhotoStore::Photo> m_photos; // what m_store holds, without reading it again
    Slideshow m_show;
    QThreadPool m_worker;
    QTimer m_timer;
    // The upload in progress: photo `number` of a batch of `of`. Forgotten
    // after a while: the phone may leave in the middle.
    struct { int number = 0; int of = 0; } m_receiving;
    QTimer m_receivingTimeout;
    QHttpServer m_server;
    QTcpServer *m_tcp = nullptr;
};
