#include "NavidromeClient.h"

#include <QCryptographicHash>
#include <QDateTime>
#include <QJsonArray>
#include <QJsonDocument>
#include <QNetworkReply>
#include <QRandomGenerator>
#include <QUrlQuery>

Q_LOGGING_CATEGORY(lcNavidrome, "music.navidrome")

namespace {

// Subsonic's API version we speak, and the client name Navidrome shows.
constexpr auto ApiVersion = "1.16.1";
constexpr auto ClientName = "gabetv-music";
// Albums per request: the library has under 400, so usually one.
constexpr int AlbumPageSize = 500;

QString newSalt()
{
    return QString::number(QRandomGenerator::global()->generate64(), 36);
}

QVariantList toList(const QJsonValue &value)
{
    return value.toArray().toVariantList();
}

} // namespace

NavidromeClient::NavidromeClient(NavidromeConfig config, QObject *parent)
    : QObject(parent)
    , m_config(std::move(config))
{
    m_network.setTransferTimeout(15000);
}

void NavidromeClient::albums(AlbumOrder order, const QString &tag)
{
    const QString type = order == AlbumOrder::Newest     ? QStringLiteral("newest")
                         : order == AlbumOrder::Frequent ? QStringLiteral("frequent")
                                                         : QStringLiteral("alphabeticalByName");
    albumPage(type, 0, {}, tag);
}

void NavidromeClient::albumPage(const QString &type, int offset, QVariantList gathered, const QString &tag)
{
    const Parameters parameters{
        {QStringLiteral("type"), type},
        {QStringLiteral("size"), QString::number(AlbumPageSize)},
        {QStringLiteral("offset"), QString::number(offset)},
    };
    call(QStringLiteral("getAlbumList2"), parameters,
         [this, type, offset, gathered = std::move(gathered), tag](const QJsonObject &response) mutable {
             const QVariantList page = toList(response.value(QStringLiteral("albumList2"))[QStringLiteral("album")]);
             gathered.append(page);
             if (page.size() == AlbumPageSize)
                 albumPage(type, offset + AlbumPageSize, std::move(gathered), tag);
             else
                 emit answered(tag, gathered);
         });
}

void NavidromeClient::artists(const QString &tag)
{
    call(QStringLiteral("getArtists"), {}, [this, tag](const QJsonObject &response) {
        // Grouped by first letter; one list for us.
        QVariantList artists;
        const QJsonArray index = response.value(QStringLiteral("artists"))[QStringLiteral("index")].toArray();
        for (const QJsonValue &letter : index)
            artists.append(toList(letter[QStringLiteral("artist")]));
        emit answered(tag, artists);
    });
}

void NavidromeClient::artist(const QString &id, const QString &tag)
{
    call(QStringLiteral("getArtist"), {{QStringLiteral("id"), id}}, [this, tag](const QJsonObject &response) {
        emit answered(tag, response.value(QStringLiteral("artist")).toObject().toVariantMap());
    });
}

void NavidromeClient::album(const QString &id, const QString &tag)
{
    call(QStringLiteral("getAlbum"), {{QStringLiteral("id"), id}}, [this, tag](const QJsonObject &response) {
        emit answered(tag, response.value(QStringLiteral("album")).toObject().toVariantMap());
    });
}

void NavidromeClient::playlists(const QString &tag)
{
    call(QStringLiteral("getPlaylists"), {}, [this, tag](const QJsonObject &response) {
        emit answered(tag, toList(response.value(QStringLiteral("playlists"))[QStringLiteral("playlist")]));
    });
}

void NavidromeClient::playlist(const QString &id, const QString &tag)
{
    call(QStringLiteral("getPlaylist"), {{QStringLiteral("id"), id}}, [this, tag](const QJsonObject &response) {
        QVariantMap playlist = response.value(QStringLiteral("playlist")).toObject().toVariantMap();
        // Named like an album's, so a page shows either.
        playlist.insert(QStringLiteral("song"), playlist.take(QStringLiteral("entry")));
        emit answered(tag, playlist);
    });
}

QUrl NavidromeClient::coverUrl(const QString &coverArtId, int size) const
{
    if (coverArtId.isEmpty() || !configured())
        return {};
    return signedUrl(QStringLiteral("getCoverArt"),
                     {{QStringLiteral("id"), coverArtId}, {QStringLiteral("size"), QString::number(size)}});
}

QUrl NavidromeClient::streamUrl(const QString &trackId) const
{
    // The file as it is: mpv decodes everything in the library.
    return signedUrl(QStringLiteral("stream"), {{QStringLiteral("id"), trackId}, {QStringLiteral("format"), QStringLiteral("raw")}});
}

void NavidromeClient::lyrics(const QString &trackId, std::function<void(const QJsonObject &)> done)
{
    call(QStringLiteral("getLyricsBySongId"), {{QStringLiteral("id"), trackId}},
         [done = std::move(done)](const QJsonObject &response) {
             done(response.value(QStringLiteral("lyricsList")).toObject());
         });
}

void NavidromeClient::reportPlaying(const QString &trackId)
{
    call(QStringLiteral("scrobble"), {{QStringLiteral("id"), trackId}, {QStringLiteral("submission"), QStringLiteral("false")}},
         [](const QJsonObject &) {});
}

void NavidromeClient::reportPlayed(const QString &trackId)
{
    const Parameters parameters{
        {QStringLiteral("id"), trackId},
        {QStringLiteral("submission"), QStringLiteral("true")},
        {QStringLiteral("time"), QString::number(QDateTime::currentMSecsSinceEpoch())},
    };
    call(QStringLiteral("scrobble"), parameters, [](const QJsonObject &) {});
}

void NavidromeClient::saveQueue(const QStringList &trackIds, const QString &currentId, qint64 positionMs)
{
    if (!configured())
        return;
    Parameters parameters;
    for (const QString &id : trackIds)
        parameters.append({QStringLiteral("id"), id});
    if (!currentId.isEmpty()) {
        parameters.append({QStringLiteral("current"), currentId});
        parameters.append({QStringLiteral("position"), QString::number(positionMs)});
    }
    call(QStringLiteral("savePlayQueue"), parameters, [](const QJsonObject &) {});
}

void NavidromeClient::loadQueue(std::function<void(const QVariantList &, const QString &, qint64)> done)
{
    call(QStringLiteral("getPlayQueue"), {}, [done = std::move(done)](const QJsonObject &response) {
        const QJsonObject queue = response.value(QStringLiteral("playQueue")).toObject();
        done(toList(queue.value(QStringLiteral("entry"))), queue.value(QStringLiteral("current")).toString(),
             queue.value(QStringLiteral("position")).toInteger());
    });
}

void NavidromeClient::call(const QString &method, const Parameters &parameters,
                           std::function<void(const QJsonObject &)> done)
{
    QNetworkRequest request(signedUrl(method, parameters));
    QNetworkReply *reply = m_network.get(request);
    connect(reply, &QNetworkReply::finished, this, [this, reply, method, done = std::move(done)] {
        reply->deleteLater();
        if (reply->error() != QNetworkReply::NoError) {
            // The error string names the URL, which carries the sign-in: only the kind of error.
            qCWarning(lcNavidrome) << method << "failed:" << reply->error();
            setError(tr("Navidrome isn't answering"));
            return;
        }
        const QJsonObject response =
            QJsonDocument::fromJson(reply->readAll()).object().value(QStringLiteral("subsonic-response")).toObject();
        if (response.value(QStringLiteral("status")).toString() != QStringLiteral("ok")) {
            const QJsonObject error = response.value(QStringLiteral("error")).toObject();
            const QString message = error.value(QStringLiteral("message")).toString();
            qCWarning(lcNavidrome) << method << "refused:" << error.value(QStringLiteral("code")).toInt() << message;
            setError(message.isEmpty() ? tr("Navidrome refused") : message);
            return;
        }
        setError({});
        done(response);
    });
}

QUrl NavidromeClient::signedUrl(const QString &method, const Parameters &parameters) const
{
    QUrl url = m_config.url;
    url.setPath(url.path().chopped(url.path().endsWith(u'/') ? 1 : 0) + QStringLiteral("/rest/") + method);

    const QString salt = newSalt();
    const QByteArray token =
        QCryptographicHash::hash((m_config.password + salt).toUtf8(), QCryptographicHash::Md5).toHex();
    QUrlQuery query;
    query.addQueryItem(QStringLiteral("u"), QString::fromUtf8(QUrl::toPercentEncoding(m_config.user)));
    query.addQueryItem(QStringLiteral("t"), QString::fromLatin1(token));
    query.addQueryItem(QStringLiteral("s"), salt);
    query.addQueryItem(QStringLiteral("v"), QString::fromLatin1(ApiVersion));
    query.addQueryItem(QStringLiteral("c"), QString::fromLatin1(ClientName));
    query.addQueryItem(QStringLiteral("f"), QStringLiteral("json"));
    for (const auto &[name, value] : parameters)
        query.addQueryItem(name, QString::fromUtf8(QUrl::toPercentEncoding(value)));
    url.setQuery(query);
    return url;
}

void NavidromeClient::setError(const QString &error)
{
    if (m_error == error)
        return;
    m_error = error;
    emit errorChanged();
}
