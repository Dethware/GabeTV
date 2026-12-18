#include "TrackWatcher.h"

#include <QDBusArgument>
#include <QDBusConnection>
#include <QDBusConnectionInterface>
#include <QDBusMessage>
#include <QDBusPendingCallWatcher>
#include <QDBusPendingReply>
#include <QDBusVariant>
#include <QLoggingCategory>

Q_LOGGING_CATEGORY(lcTracks, "visualizer.tracks")

namespace {

const QString MprisPath = QStringLiteral("/org/mpris/MediaPlayer2");
const QString MprisPlayer = QStringLiteral("org.mpris.MediaPlayer2.Player");
const QString Properties = QStringLiteral("org.freedesktop.DBus.Properties");

QVariantMap toMap(const QVariant &value)
{
    QVariant variant = value;
    if (variant.canConvert<QDBusVariant>())
        variant = variant.value<QDBusVariant>().variant();
    if (variant.canConvert<QDBusArgument>()) {
        QVariantMap map;
        variant.value<QDBusArgument>() >> map;
        return map;
    }
    return variant.toMap();
}

QStringList toStrings(const QVariant &value)
{
    QVariant variant = value;
    if (variant.canConvert<QDBusVariant>())
        variant = variant.value<QDBusVariant>().variant();
    if (variant.canConvert<QDBusArgument>()) {
        QStringList list;
        variant.value<QDBusArgument>() >> list;
        return list;
    }
    return variant.toStringList();
}

} // namespace

TrackWatcher::TrackWatcher(QObject *parent)
    : QObject(parent)
{
    auto bus = QDBusConnection::sessionBus();
    // Any sender: every player's changes, whichever comes and goes.
    bus.connect(QString(), MprisPath, Properties, QStringLiteral("PropertiesChanged"), this,
                SLOT(propertiesChanged(QString, QVariantMap, QStringList, QDBusMessage)));
    bus.connect(QStringLiteral("org.freedesktop.DBus"), QStringLiteral("/org/freedesktop/DBus"),
                QStringLiteral("org.freedesktop.DBus"), QStringLiteral("NameOwnerChanged"), this,
                SLOT(nameOwnerChanged(QString, QString, QString)));

    // What the players play now, so their first change after this counts and this doesn't.
    if (QDBusConnectionInterface *names = bus.interface()) {
        for (const QString &name : names->registeredServiceNames().value())
            if (name.startsWith(QLatin1String("org.mpris.MediaPlayer2.")))
                readSong(name);
    }
}

void TrackWatcher::readSong(const QString &player)
{
    auto bus = QDBusConnection::sessionBus();
    QDBusConnectionInterface *names = bus.interface();
    if (!names)
        return;
    const QString sender = names->serviceOwner(player).value();
    if (sender.isEmpty())
        return;
    auto call = QDBusMessage::createMethodCall(player, MprisPath, Properties, QStringLiteral("Get"));
    call << MprisPlayer << QStringLiteral("Metadata");
    auto *watcher = new QDBusPendingCallWatcher(bus.asyncCall(call), this);
    connect(watcher, &QDBusPendingCallWatcher::finished, this, [this, sender](QDBusPendingCallWatcher *finished) {
        finished->deleteLater();
        const QDBusPendingReply<QDBusVariant> reply = *finished;
        if (reply.isError() || m_songs.contains(sender))
            return;
        QString title, artist;
        remember(sender, reply.value().variant(), &title, &artist);
        qCInfo(lcTracks, "playing: %s – %s", qPrintable(artist), qPrintable(title));
    });
}

void TrackWatcher::nameOwnerChanged(const QString &, const QString &oldOwner, const QString &newOwner)
{
    if (newOwner.isEmpty() && !oldOwner.isEmpty())
        m_songs.remove(oldOwner);
}

void TrackWatcher::propertiesChanged(const QString &interface, const QVariantMap &changed, const QStringList &,
                                     const QDBusMessage &message)
{
    if (interface != MprisPlayer || message.service().isEmpty())
        return;
    const auto metadata = changed.constFind(QStringLiteral("Metadata"));
    if (metadata == changed.constEnd())
        return;
    QString title, artist;
    if (remember(message.service(), *metadata, &title, &artist)) {
        qCInfo(lcTracks, "new song: %s – %s", qPrintable(artist), qPrintable(title));
        emit songChanged(title, artist);
    }
}

bool TrackWatcher::remember(const QString &sender, const QVariant &metadata, QString *title, QString *artist)
{
    const QVariantMap map = toMap(metadata);
    *title = map.value(QStringLiteral("xesam:title")).toString();
    QStringList artists = toStrings(map.value(QStringLiteral("xesam:artist")));
    artists.removeAll(QString());
    *artist = artists.join(QStringLiteral(", "));
    // A page between videos, or frozen, has no title: not a song.
    if (title->isEmpty())
        return false;
    const QString song = *title + QLatin1Char('\n') + *artist;
    const auto known = m_songs.constFind(sender);
    const bool isNew = known != m_songs.constEnd() && *known != song;
    const bool first = known == m_songs.constEnd();
    m_songs.insert(sender, song);
    // A player that wasn't there at the start: its first song is new too.
    return isNew || first;
}
