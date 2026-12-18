#pragma once

#include <QDBusMessage>
#include <QHash>
#include <QObject>
#include <QString>
#include <QVariantMap>
#include <QtQml/qqmlregistration.h>

// When the song changes, in any player on the session bus (YouTube's, Jellyfin's, anything
// with MPRIS): its title or artist differs from what that player had before. Each player's
// song at the start counts as known, so starting doesn't count as a change.
class TrackWatcher : public QObject
{
    Q_OBJECT
    QML_ELEMENT

public:
    explicit TrackWatcher(QObject *parent = nullptr);

signals:
    void songChanged(const QString &title, const QString &artist);

private slots:
    // The message says which player sent it.
    void propertiesChanged(const QString &interface, const QVariantMap &changed, const QStringList &invalidated,
                           const QDBusMessage &message);
    void nameOwnerChanged(const QString &name, const QString &oldOwner, const QString &newOwner);

private:
    void readSong(const QString &player);
    // True when the player's song is new (and remembers it).
    bool remember(const QString &sender, const QVariant &metadata, QString *title, QString *artist);

    // By the player's unique bus name: its song, as "title\nartist".
    QHash<QString, QString> m_songs;
};
