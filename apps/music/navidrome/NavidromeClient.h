#pragma once

#include "NavidromeConfig.h"

#include <QJsonObject>
#include <QLoggingCategory>
#include <QNetworkAccessManager>
#include <QObject>
#include <QUrl>
#include <QVariantList>
#include <QtQml/qqmlregistration.h>

#include <functional>

Q_DECLARE_LOGGING_CATEGORY(lcNavidrome)

// Navidrome's Subsonic API (with OpenSubsonic's additions), as the TV's user. Every request
// signs in with a token: md5(password + salt) and a new salt (DEVELOPMENT.md, Navidrome).
// Answers come back as plain lists and maps for QML: albums, tracks and so on are the API's
// own objects, as `getAlbumList2` and `getAlbum` give them.
//
// Created in main.cpp and given to QML and to the Player.
class NavidromeClient : public QObject
{
    Q_OBJECT
    QML_ELEMENT
    QML_UNCREATABLE("Created by main.cpp")

    // Whether navidrome.conf is there and complete, and the last request's error ("" after
    // one that worked).
    Q_PROPERTY(bool configured READ configured CONSTANT)
    Q_PROPERTY(QString error READ error NOTIFY errorChanged)

public:
    enum class AlbumOrder { Newest, Frequent, ByName };
    Q_ENUM(AlbumOrder)

    using Parameters = QList<std::pair<QString, QString>>;

    explicit NavidromeClient(NavidromeConfig config, QObject *parent = nullptr);

    bool configured() const { return m_config.isComplete(); }
    QString error() const { return m_error; }

    // Browsing, for QML. Each answers with answered(tag, result), the request's own `tag`
    // with it, so a page knows its answer from another's; nothing when the request fails
    // (`error` says why).
    //
    // albums: every album in that order (a list of album objects).
    Q_INVOKABLE void albums(NavidromeClient::AlbumOrder order, const QString &tag);
    // artists: every album artist (a list of artist objects).
    Q_INVOKABLE void artists(const QString &tag);
    // artist: the artist object with its albums in `album`.
    Q_INVOKABLE void artist(const QString &id, const QString &tag);
    // album: the album object with its tracks in `song`.
    Q_INVOKABLE void album(const QString &id, const QString &tag);
    // playlists: every playlist the user sees (a list of playlist objects).
    Q_INVOKABLE void playlists(const QString &tag);
    // playlist: the playlist object with its tracks in `song` (the API's `entry`).
    Q_INVOKABLE void playlist(const QString &id, const QString &tag);

    // URLs with the sign-in in them, for Image and for mpv. Never logged.
    Q_INVOKABLE QUrl coverUrl(const QString &coverArtId, int size) const;
    QUrl streamUrl(const QString &trackId) const;

    // For the Player.
    void lyrics(const QString &trackId, std::function<void(const QJsonObject &lyricsList)> done);
    void reportPlaying(const QString &trackId);
    void reportPlayed(const QString &trackId);
    void saveQueue(const QStringList &trackIds, const QString &currentId, qint64 positionMs);
    void loadQueue(std::function<void(const QVariantList &tracks, const QString &currentId, qint64 positionMs)> done);

signals:
    void answered(const QString &tag, const QVariant &result);
    void errorChanged();

private:
    // A signed request to `method` (`getAlbum`, …) with its own parameters; `done` gets the
    // answer's `subsonic-response` when its status is ok.
    void call(const QString &method, const Parameters &parameters,
                        std::function<void(const QJsonObject &response)> done);
    QUrl signedUrl(const QString &method, const Parameters &parameters) const;
    // Every album of one order, 500 at a time, gathered into `gathered`.
    void albumPage(const QString &type, int offset, QVariantList gathered, const QString &tag);
    void setError(const QString &error);

    NavidromeConfig m_config;
    QNetworkAccessManager m_network;
    QString m_error;
};
