// SPDX-License-Identifier: MIT
#pragma once

#include "photostore.h"

#include <QAbstractListModel>
#include <QColor>
#include <QDateTime>
#include <QFileSystemWatcher>
#include <QJsonObject>
#include <QNetworkAccessManager>
#include <QTimer>
#include <QUrl>
#include <QVariantMap>
#include <QtQml/qqmlregistration.h>

// The photo library as the "Fondos y fotos" screen sees it: a list model with
// one row per photo, oldest first, and the slideshow's settings.
//
// espresso-photos is the only one that writes the library. This side asks it
// for changes over HTTP, the same API as the web page, and reads the pictures
// straight from the disk. There is no polling: the service rewrites show.json
// with every change, the kernel tells (inotify), and only then is the state
// asked for again. All of it only while `active`, with the screen open.
//   ESPRESSO_PHOTOS      the library (default: /var/lib/espresso-photos)
//   ESPRESSO_PHOTOS_URL  the service (default: http://127.0.0.1)
class Photos : public QAbstractListModel
{
    Q_OBJECT
    QML_ELEMENT
    QML_SINGLETON
    Q_PROPERTY(bool active READ active WRITE setActive NOTIFY activeChanged)
    Q_PROPERTY(Status status READ status NOTIFY changed)
    Q_PROPERTY(int count READ count NOTIFY changed)
    Q_PROPERTY(int rotating READ rotating NOTIFY changed) // photos in the rotation
    Q_PROPERTY(QString current READ current NOTIFY changed)
    Q_PROPERTY(int every READ every NOTIFY changed)       // minutes, 0: fixed
    Q_PROPERTY(bool shuffle READ shuffle NOTIFY changed)
    Q_PROPERTY(QDateTime next READ next NOTIFY changed)   // invalid: it does not change
    // "24 fotos · Cambia cada 30 min", for whoever leads to the photos.
    Q_PROPERTY(QString summary READ summary NOTIFY changed)
    // Uploads on their way: photo `receiving` of `receivingOf` (0: none).
    Q_PROPERTY(int receiving READ receiving NOTIFY changed)
    Q_PROPERTY(int receivingOf READ receivingOf NOTIFY changed)
    // The copy on the microSD, in bytes free and photos: `restorable` are only
    // on the card, `restoring` are on their way back.
    Q_PROPERTY(CardState cardState READ cardState NOTIFY changed)
    Q_PROPERTY(double cardFree READ cardFree NOTIFY changed)
    Q_PROPERTY(int restorable READ restorable NOTIFY changed)
    Q_PROPERTY(int restoring READ restoring NOTIFY changed)
    // How other devices reach the service: a port to add to the address
    // (":8080", empty for 80) and the tablet's name on the network.
    Q_PROPERTY(QString portSuffix READ portSuffix CONSTANT)
    Q_PROPERTY(QString hostName READ hostName CONSTANT)

public:
    enum Status { Loading, Ready, Offline };
    Q_ENUM(Status)
    enum CardState { NoCard, CardReady, CardCopying, CardRestoring, CardFailed };
    Q_ENUM(CardState)
    enum Role { PhotoIdRole = Qt::UserRole + 1, NameRole, ThumbRole, RotatingRole, ShownRole };

    explicit Photos(QObject *parent = nullptr);

    bool active() const { return m_active; }
    void setActive(bool active);
    Status status() const { return m_status; }
    int count() const { return int(m_rows.size()); }
    int rotating() const;
    QString current() const { return m_current; }
    int every() const { return m_every; }
    bool shuffle() const { return m_shuffle; }
    QDateTime next() const { return m_next; }
    QString summary() const;
    int receiving() const { return m_receiving; }
    int receivingOf() const { return m_receivingOf; }
    CardState cardState() const { return m_cardState; }
    double cardFree() const { return m_cardFree; }
    int restorable() const { return m_restorable; }
    int restoring() const { return m_restoring; }
    QString portSuffix() const;
    QString hostName() const;

    int rowCount(const QModelIndex &parent = {}) const override;
    QVariant data(const QModelIndex &index, int role) const override;
    QHash<int, QByteArray> roleNames() const override;

    // Everything about one photo: photoId, name, rotating, shown, scrim, the
    // paths thumb, screen and frost, and its palette: accent, onAccent, deep.
    // Empty when there is no such photo.
    Q_INVOKABLE QVariantMap photo(const QString &id) const;

    Q_INVOKABLE void show(const QString &id);
    Q_INVOKABLE void showNext(); // the one the slideshow would pick, now
    Q_INVOKABLE void setRotating(const QString &id, bool rotating);
    Q_INVOKABLE void setEvery(int minutes);
    Q_INVOKABLE void setShuffle(bool shuffle);
    Q_INVOKABLE void remove(const QString &id);
    Q_INVOKABLE void restoreCard();  // brings back what only the card has
    Q_INVOKABLE void setCardAside(); // or leaves it there, and starts anew

    // Pure helper, unit tested.
    static QString summaryFor(int count, int rotating, int every);

signals:
    void activeChanged();
    void changed();
    void failed(); // a change that was asked for could not be made

private:
    struct Row {
        QString id;
        QString name;
        int rev = 0;
        bool rotating = true;
        bool shown = false;
        double scrim = 0;
        QColor accent, onAccent, deep;
        bool operator==(const Row &o) const;
    };

    void refresh();
    void change(const QByteArray &verb, const QString &path, const QJsonObject &body = {});
    void send(const QByteArray &verb, const QString &path, const QByteArray &body, bool isChange);
    void apply(const QJsonObject &state);
    void setRows(const QList<Row> &next);
    QString path(const Row &row, PhotoStore::File file) const;

    const QString m_library;
    const QUrl m_service;
    const PhotoStore m_store;
    QNetworkAccessManager m_network;
    QFileSystemWatcher m_watcher;
    QTimer m_settle;
    QTimer m_retry;

    bool m_active = false;
    Status m_status = Loading;
    QList<Row> m_rows;
    QString m_current;
    int m_every = 30;
    bool m_shuffle = true;
    QDateTime m_next;
    int m_receiving = 0;
    int m_receivingOf = 0;
    CardState m_cardState = NoCard;
    double m_cardFree = 0;
    int m_restorable = 0;
    int m_restoring = 0;
};
