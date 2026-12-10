#include "Library.h"

#include "ItemModel.h"
#include "NavidromeClient.h"

#include <QJsonArray>
#include <QQmlEngine>

namespace {

// Albums per request: the library has under 400, so usually one.
constexpr int AlbumPageSize = 500;
// After a failure, the next try; a load older than this is redone when the player is shown.
constexpr int RetryAfterMs = 30 * 1000;
constexpr qint64 StaleAfterMs = 5 * 60 * 1000;

QVariantList toList(const QJsonValue &value)
{
    return value.toArray().toVariantList();
}

} // namespace

Listing::Listing(Kind kind, const QString &id, NavidromeClient *client)
    : m_kind(kind)
    , m_id(id)
    , m_client(client)
    , m_items(new ItemModel(this))
{
    load();
}

void Listing::load()
{
    m_status = Status::Loading;
    m_error.clear();
    emit statusChanged();

    // Each kind's method, the object in the answer, and the list in that object.
    const auto [method, object, list] =
        m_kind == Kind::Album      ? std::tuple{QStringLiteral("getAlbum"), QStringLiteral("album"), QStringLiteral("song")}
        : m_kind == Kind::Playlist ? std::tuple{QStringLiteral("getPlaylist"), QStringLiteral("playlist"), QStringLiteral("entry")}
                                   : std::tuple{QStringLiteral("getArtist"), QStringLiteral("artist"), QStringLiteral("album")};
    QPointer<Listing> self(this);
    m_client->call(
        method, {{QStringLiteral("id"), m_id}},
        [self, object, list](const QJsonObject &response) {
            if (!self)
                return;
            QVariantMap info = response.value(object).toObject().toVariantMap();
            self->m_items->setItems(info.take(list).toList());
            self->m_info = info;
            self->m_status = Status::Ready;
            emit self->statusChanged();
        },
        [self](const QString &error) {
            if (!self)
                return;
            self->m_error = error;
            self->m_status = Status::Failed;
            emit self->statusChanged();
        });
}

Library::Library(NavidromeClient *client, QObject *parent)
    : QObject(parent)
    , m_client(client)
    , m_albums(new ItemModel(this))
    , m_artists(new ItemModel(this))
    , m_playlists(new ItemModel(this))
    , m_recentlyPlayed(new ItemModel(this))
{
    m_retry.setSingleShot(true);
    m_retry.setInterval(RetryAfterMs);
    connect(&m_retry, &QTimer::timeout, this, &Library::refresh);
    refresh();
}

void Library::refresh()
{
    if (m_pending > 0 || !m_client->configured())
        return;
    m_retry.stop();
    m_pending = 4;
    m_failed = false;

    albumPage(0, {});
    m_client->call(
        QStringLiteral("getArtists"), {},
        [this](const QJsonObject &response) {
            // Grouped by first letter; one list for us.
            QVariantList artists;
            const QJsonArray index = response.value(QStringLiteral("artists"))[QStringLiteral("index")].toArray();
            for (const QJsonValue &letter : index)
                artists.append(toList(letter[QStringLiteral("artist")]));
            m_artists->merge(artists);
            loadedPart();
        },
        [this](const QString &error) { failed(error); });
    // Albums in the order the user last played them; enough for a row.
    m_client->call(
        QStringLiteral("getAlbumList2"), {{QStringLiteral("type"), QStringLiteral("recent")}, {QStringLiteral("size"), QStringLiteral("40")}},
        [this](const QJsonObject &response) {
            // In its own order: replaced, not merged.
            m_recentlyPlayed->setItems(toList(response.value(QStringLiteral("albumList2"))[QStringLiteral("album")]));
            loadedPart();
        },
        [this](const QString &error) { failed(error); });
    m_client->call(
        QStringLiteral("getPlaylists"), {},
        [this](const QJsonObject &response) {
            m_playlists->merge(toList(response.value(QStringLiteral("playlists"))[QStringLiteral("playlist")]));
            loadedPart();
        },
        [this](const QString &error) { failed(error); });
}

void Library::refreshIfStale()
{
    if (!m_lastLoad.isValid() || m_lastLoad.elapsed() > StaleAfterMs)
        refresh();
}

void Library::albumPage(int offset, QVariantList gathered)
{
    const NavidromeClient::Parameters parameters{
        {QStringLiteral("type"), QStringLiteral("alphabeticalByName")},
        {QStringLiteral("size"), QString::number(AlbumPageSize)},
        {QStringLiteral("offset"), QString::number(offset)},
    };
    m_client->call(
        QStringLiteral("getAlbumList2"), parameters,
        [this, offset, gathered = std::move(gathered)](const QJsonObject &response) mutable {
            const QVariantList page = toList(response.value(QStringLiteral("albumList2"))[QStringLiteral("album")]);
            gathered.append(page);
            if (page.size() == AlbumPageSize) {
                albumPage(offset + AlbumPageSize, std::move(gathered));
                return;
            }
            m_albums->merge(gathered);
            loadedPart();
        },
        [this](const QString &error) { failed(error); });
}

void Library::loadedPart()
{
    if (--m_pending > 0)
        return;
    if (m_failed) {
        m_retry.start();
        return;
    }
    m_lastLoad.start();
    m_loaded = true;
    m_error.clear();
    emit statusChanged();
}

void Library::failed(const QString &error)
{
    m_failed = true;
    m_error = error;
    emit statusChanged();
    loadedPart();
}

Listing *Library::album(const QString &id)
{
    return listing(Listing::Kind::Album, id);
}

Listing *Library::playlist(const QString &id)
{
    return listing(Listing::Kind::Playlist, id);
}

Listing *Library::artist(const QString &id)
{
    return listing(Listing::Kind::Artist, id);
}

Listing *Library::listing(Listing::Kind kind, const QString &id)
{
    auto *listing = new Listing(kind, id, m_client);
    QQmlEngine::setObjectOwnership(listing, QQmlEngine::JavaScriptOwnership);
    return listing;
}
