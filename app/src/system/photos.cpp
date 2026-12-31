// SPDX-License-Identifier: MIT
#include "photos.h"

#include <QJsonArray>
#include <QJsonDocument>
#include <QNetworkReply>
#include <QNetworkRequest>
#include <QSet>
#include <QSysInfo>

#include <algorithm>

namespace {
// A deletion may wait for a photo that is being processed, about a second each.
constexpr int kTimeoutMs = 15'000;
constexpr int kRetryMs = 3'000;
} // namespace

bool Photos::Row::operator==(const Row &o) const
{
    return id == o.id && name == o.name && rev == o.rev && rotating == o.rotating && shown == o.shown
           && scrim == o.scrim && accent == o.accent && onAccent == o.onAccent && deep == o.deep;
}

Photos::Photos(QObject *parent)
    : QAbstractListModel(parent),
      m_library(qEnvironmentVariable("ESPRESSO_PHOTOS", QStringLiteral("/var/lib/espresso-photos"))),
      m_service(qEnvironmentVariable("ESPRESSO_PHOTOS_URL", QStringLiteral("http://127.0.0.1"))),
      m_store(m_library)
{
    // One change can touch the directory more than once.
    m_settle.setSingleShot(true);
    m_settle.setInterval(50);
    connect(&m_settle, &QTimer::timeout, this, &Photos::refresh);
    connect(&m_watcher, &QFileSystemWatcher::directoryChanged, &m_settle, qOverload<>(&QTimer::start));
    // Only while the service does not answer.
    m_retry.setSingleShot(true);
    m_retry.setInterval(kRetryMs);
    connect(&m_retry, &QTimer::timeout, this, &Photos::refresh);
}

void Photos::setActive(bool active)
{
    if (m_active == active)
        return;
    m_active = active;
    if (active) {
        refresh();
    } else {
        m_settle.stop();
        m_retry.stop();
        if (!m_watcher.directories().isEmpty())
            m_watcher.removePaths(m_watcher.directories());
    }
    emit activeChanged();
}

int Photos::rotating() const
{
    return int(std::count_if(m_rows.begin(), m_rows.end(), [](const Row &row) { return row.rotating; }));
}

QString Photos::portSuffix() const
{
    const int port = m_service.port(80);
    return port == 80 ? QString() : QStringLiteral(":%1").arg(port);
}

QString Photos::hostName() const
{
    return QSysInfo::machineHostName().section(QLatin1Char('.'), 0, 0) + QStringLiteral(".local");
}

// ---- The model -------------------------------------------------------------

int Photos::rowCount(const QModelIndex &parent) const
{
    return parent.isValid() ? 0 : count();
}

QVariant Photos::data(const QModelIndex &index, int role) const
{
    if (!checkIndex(index, CheckIndexOption::IndexIsValid))
        return {};
    const Row &row = m_rows.at(index.row());
    switch (role) {
    case PhotoIdRole: return row.id;
    case NameRole: return row.name;
    case ThumbRole: return path(row, PhotoStore::Thumb);
    case RotatingRole: return row.rotating;
    case ShownRole: return row.shown;
    default: return {};
    }
}

QHash<int, QByteArray> Photos::roleNames() const
{
    return {{PhotoIdRole, "photoId"}, {NameRole, "name"}, {ThumbRole, "thumb"},
            {RotatingRole, "rotating"}, {ShownRole, "shown"}};
}

QVariantMap Photos::photo(const QString &id) const
{
    const auto row = std::find_if(m_rows.begin(), m_rows.end(), [&](const Row &r) { return r.id == id; });
    if (row == m_rows.end())
        return {};
    return {{QStringLiteral("photoId"), row->id},
            {QStringLiteral("name"), row->name},
            {QStringLiteral("rotating"), row->rotating},
            {QStringLiteral("shown"), row->shown},
            {QStringLiteral("scrim"), row->scrim},
            {QStringLiteral("thumb"), path(*row, PhotoStore::Thumb)},
            {QStringLiteral("screen"), path(*row, PhotoStore::Screen)},
            {QStringLiteral("frost"), path(*row, PhotoStore::Frost)},
            {QStringLiteral("accent"), row->accent},
            {QStringLiteral("onAccent"), row->onAccent},
            {QStringLiteral("deep"), row->deep}};
}

QString Photos::path(const Row &row, PhotoStore::File file) const
{
    PhotoStore::Photo photo;
    photo.id = row.id;
    photo.rev = row.rev;
    return m_store.path(photo, file);
}

// Goes from one list to the other in small steps, so the grid keeps its place
// and the pictures it already has.
void Photos::setRows(const QList<Row> &next)
{
    QSet<QString> kept;
    for (const Row &row : next)
        kept.insert(row.id);
    for (int i = count() - 1; i >= 0; --i) {
        if (!kept.contains(m_rows.at(i).id)) {
            beginRemoveRows({}, i, i);
            m_rows.removeAt(i);
            endRemoveRows();
        }
    }
    for (int i = 0; i < next.size(); ++i) {
        const Row &row = next.at(i);
        if (i < count() && m_rows.at(i).id == row.id) {
            if (!(m_rows.at(i) == row)) {
                m_rows[i] = row;
                emit dataChanged(index(i), index(i));
            }
        } else if (std::any_of(m_rows.begin(), m_rows.end(), [&](const Row &r) { return r.id == row.id; })) {
            beginResetModel(); // another order (the date was changed): rare
            m_rows = next;
            endResetModel();
            return;
        } else {
            beginInsertRows({}, i, i);
            m_rows.insert(i, row);
            endInsertRows();
        }
    }
}

// ---- The service -----------------------------------------------------------

void Photos::refresh()
{
    if (!m_active)
        return;
    // Here and not once: the directory may appear later, with the service.
    if (m_watcher.directories().isEmpty())
        m_watcher.addPath(m_library);
    send("GET", QStringLiteral("/api/state"), {}, false);
}

void Photos::show(const QString &id)
{
    change("PUT", QStringLiteral("/api/show"), {{QStringLiteral("current"), id}});
}

void Photos::showNext()
{
    change("POST", QStringLiteral("/api/show/next"));
}

void Photos::setRotating(const QString &id, bool rotating)
{
    change("PATCH", QStringLiteral("/api/photos/") + id, {{QStringLiteral("rotating"), rotating}});
}

void Photos::setEvery(int minutes)
{
    change("PUT", QStringLiteral("/api/show"), {{QStringLiteral("every"), minutes}});
}

void Photos::setShuffle(bool shuffle)
{
    change("PUT", QStringLiteral("/api/show"), {{QStringLiteral("shuffle"), shuffle}});
}

void Photos::remove(const QString &id)
{
    change("DELETE", QStringLiteral("/api/photos/") + id);
}

void Photos::restoreCard()
{
    change("POST", QStringLiteral("/api/card/restore"));
}

void Photos::setCardAside()
{
    change("POST", QStringLiteral("/api/card/aside"));
}

void Photos::change(const QByteArray &verb, const QString &path, const QJsonObject &body)
{
    send(verb, path, body.isEmpty() ? QByteArray() : QJsonDocument(body).toJson(QJsonDocument::Compact), true);
}

void Photos::send(const QByteArray &verb, const QString &path, const QByteArray &body, bool isChange)
{
    QUrl url = m_service;
    url.setPath(path);
    QNetworkRequest request(url);
    request.setTransferTimeout(kTimeoutMs);
    request.setHeader(QNetworkRequest::ContentTypeHeader, QByteArrayLiteral("application/json"));
    QNetworkReply *reply = m_network.sendCustomRequest(request, verb, body);
    connect(reply, &QNetworkReply::finished, this, [this, reply, isChange] {
        reply->deleteLater();
        // Any HTTP answer means that the service is there, also a refusal.
        const bool answered = reply->attribute(QNetworkRequest::HttpStatusCodeAttribute).isValid();
        if (reply->error() == QNetworkReply::NoError) {
            apply(QJsonDocument::fromJson(reply->readAll()).object());
        } else if (!answered) {
            m_status = Offline;
            if (m_active)
                m_retry.start();
            emit changed();
        }
        if (isChange && reply->error() != QNetworkReply::NoError) {
            emit failed();
            m_settle.start(); // see what is there now
        }
    });
}

void Photos::apply(const QJsonObject &state)
{
    m_status = Ready;
    m_retry.stop();
    m_current = state[QStringLiteral("current")].toString();
    m_every = state[QStringLiteral("every")].toInt();
    m_shuffle = state[QStringLiteral("shuffle")].toBool(true);
    m_next = QDateTime::fromString(state[QStringLiteral("next")].toString(), Qt::ISODate);
    const QJsonValue receiving = state[QStringLiteral("receiving")];
    m_receiving = receiving[QStringLiteral("number")].toInt();
    m_receivingOf = receiving[QStringLiteral("of")].toInt();

    static const QHash<QString, CardState> cardStates{{QStringLiteral("ok"), CardReady},
                                                      {QStringLiteral("copying"), CardCopying},
                                                      {QStringLiteral("restoring"), CardRestoring},
                                                      {QStringLiteral("failed"), CardFailed}};
    const QJsonValue card = state[QStringLiteral("card")];
    m_cardState = cardStates.value(card[QStringLiteral("state")].toString(), NoCard);
    m_cardFree = card[QStringLiteral("free")].toDouble();
    m_restorable = card[QStringLiteral("restorable")].toInt();
    m_restoring = card[QStringLiteral("restoring")].toInt();

    const auto color = [](const QJsonValue &v) { return QColor(v.toString()); };
    QList<Row> rows;
    for (const QJsonValue &v : state[QStringLiteral("photos")].toArray()) {
        Row row;
        row.id = v[QStringLiteral("id")].toString();
        row.name = v[QStringLiteral("name")].toString();
        row.rev = v[QStringLiteral("rev")].toInt();
        row.rotating = v[QStringLiteral("rotating")].toBool(true);
        row.shown = row.id == m_current;
        row.scrim = v[QStringLiteral("scrim")].toDouble();
        row.accent = color(v[QStringLiteral("accent")]);
        row.onAccent = color(v[QStringLiteral("onAccent")]);
        row.deep = color(v[QStringLiteral("deep")]);
        rows.append(row);
    }
    setRows(rows);
    emit changed();
}

QString Photos::summary() const
{
    return m_status == Ready ? summaryFor(count(), rotating(), m_every)
        : m_status == Offline ? QStringLiteral("No disponible") : QString();
}

QString Photos::summaryFor(int count, int rotating, int every)
{
    if (count == 0)
        return QStringLiteral("Todavía no hay fotos");
    const QString photos = count == 1 ? QStringLiteral("1 foto") : QStringLiteral("%1 fotos").arg(count);
    if (every == 0 || rotating < 2)
        return photos + QStringLiteral(" · No cambia sola");
    const QString period = every == 1440 ? QStringLiteral("día")
        : every == 60 ? QStringLiteral("hora") : QStringLiteral("%1 min").arg(every);
    return photos + QStringLiteral(" · Cambia cada ") + period;
}
