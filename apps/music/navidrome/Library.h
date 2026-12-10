#pragma once

#include <QElapsedTimer>
#include <QObject>
#include <QPointer>
#include <QTimer>
#include <QVariantMap>
#include <QtQml/qqmlregistration.h>

class ItemModel;
class NavidromeClient;

// One album's or playlist's details and tracks, or one artist's details and albums, as a page
// shows them. Made by the Library when a page asks; it fills itself in from Navidrome.
class Listing : public QObject
{
    Q_OBJECT
    QML_ELEMENT
    QML_UNCREATABLE("Made by the Library")

    Q_PROPERTY(Kind kind READ kind CONSTANT)
    Q_PROPERTY(QString id READ id CONSTANT)
    Q_PROPERTY(Status status READ status NOTIFY statusChanged)
    Q_PROPERTY(QString error READ error NOTIFY statusChanged)
    // The album, playlist or artist object, without its list.
    Q_PROPERTY(QVariantMap info READ info NOTIFY statusChanged)
    // Tracks of an album or a playlist, albums of an artist.
    Q_PROPERTY(ItemModel *items READ items CONSTANT)

public:
    enum class Kind { Album, Playlist, Artist };
    Q_ENUM(Kind)
    enum class Status { Loading, Ready, Failed };
    Q_ENUM(Status)

    Listing(Kind kind, const QString &id, NavidromeClient *client);

    Kind kind() const { return m_kind; }
    QString id() const { return m_id; }
    Status status() const { return m_status; }
    QString error() const { return m_error; }
    QVariantMap info() const { return m_info; }
    ItemModel *items() const { return m_items; }

    // Asks Navidrome again (after a failure).
    Q_INVOKABLE void load();

signals:
    void statusChanged();

private:
    const Kind m_kind;
    const QString m_id;
    NavidromeClient *m_client;
    Status m_status = Status::Loading;
    QString m_error;
    QVariantMap m_info;
    ItemModel *m_items;
};

// The library on Navidrome: every album, album artist and playlist, and the albums played
// lately (the TV's user's, newest first), kept for the whole run
// and brought up to date in place (rows changed, added, removed; a view keeps its place).
// Loaded at start, again half a minute after a failure, and when the player is shown after
// a while away (refreshIfStale).
class Library : public QObject
{
    Q_OBJECT
    QML_ELEMENT
    QML_UNCREATABLE("Created by main.cpp")

    Q_PROPERTY(ItemModel *albums READ albums CONSTANT)
    Q_PROPERTY(ItemModel *artists READ artists CONSTANT)
    Q_PROPERTY(ItemModel *playlists READ playlists CONSTANT)
    Q_PROPERTY(ItemModel *recentlyPlayed READ recentlyPlayed CONSTANT)
    // Something came at least once; the last load's error ("" when it worked).
    Q_PROPERTY(bool loaded READ loaded NOTIFY statusChanged)
    Q_PROPERTY(QString error READ error NOTIFY statusChanged)

public:
    explicit Library(NavidromeClient *client, QObject *parent = nullptr);

    ItemModel *albums() const { return m_albums; }
    ItemModel *artists() const { return m_artists; }
    ItemModel *playlists() const { return m_playlists; }
    ItemModel *recentlyPlayed() const { return m_recentlyPlayed; }
    bool loaded() const { return m_loaded; }
    QString error() const { return m_error; }

    Q_INVOKABLE void refresh();
    // Refreshes when the last load is more than a few minutes old.
    Q_INVOKABLE void refreshIfStale();

    // A page's listing; the page owns it.
    Q_INVOKABLE Listing *album(const QString &id);
    Q_INVOKABLE Listing *playlist(const QString &id);
    Q_INVOKABLE Listing *artist(const QString &id);

signals:
    void statusChanged();

private:
    void albumPage(int offset, QVariantList gathered);
    void loadedPart();
    void failed(const QString &error);
    Listing *listing(Listing::Kind kind, const QString &id);

    NavidromeClient *m_client;
    ItemModel *m_albums;
    ItemModel *m_artists;
    ItemModel *m_playlists;
    ItemModel *m_recentlyPlayed;
    bool m_loaded = false;
    QString m_error;
    // Parts of the current load still to come (albums, artists, playlists, recently played),
    // and whether one
    // of them failed.
    int m_pending = 0;
    bool m_failed = false;
    QElapsedTimer m_lastLoad;
    QTimer m_retry;
};
