#include "Mpris.h"

#include "ItemModel.h"
#include "Player.h"

#include <QDBusConnection>
#include <QDBusMessage>
#include <QRegularExpression>

namespace {

constexpr auto ServiceName = "org.mpris.MediaPlayer2.music";
constexpr auto ObjectPath = "/org/mpris/MediaPlayer2";
constexpr auto PlayerInterface = "org.mpris.MediaPlayer2.Player";

} // namespace

Mpris::Mpris(Player *player, QObject *parent)
    : QObject(parent)
    , m_player(player)
{
    new MprisRoot(this);
    auto *adaptor = new MprisPlayer(this);

    connect(player, &Player::playingChanged, this, [this] {
        playerPropertiesChanged({{QStringLiteral("PlaybackStatus"), playbackStatus()}});
    });
    auto controlsChanged = [this, adaptor] {
        playerPropertiesChanged({
            {QStringLiteral("Metadata"), metadata()},
            {QStringLiteral("CanGoNext"), adaptor->canGoNext()},
            {QStringLiteral("CanGoPrevious"), adaptor->canGoPrevious()},
            {QStringLiteral("CanPlay"), adaptor->canPlay()},
            {QStringLiteral("CanPause"), adaptor->canPlay()},
            {QStringLiteral("CanSeek"), adaptor->canPlay()},
        });
    };
    connect(player, &Player::currentChanged, this, controlsChanged);
    connect(player, &Player::currentIndexChanged, this, controlsChanged);
    connect(player->queue(), &ItemModel::countChanged, this, controlsChanged);
    // The length is known only once the file has loaded.
    connect(player, &Player::durationChanged, this, [this] {
        playerPropertiesChanged({{QStringLiteral("Metadata"), metadata()}});
    });
    connect(player, &Player::seeked, adaptor, [adaptor](qint64 positionMs) { emit adaptor->Seeked(positionMs * 1000); });
}

bool Mpris::start()
{
    QDBusConnection bus = QDBusConnection::sessionBus();
    if (!bus.isConnected())
        return false;
    return bus.registerObject(QString::fromLatin1(ObjectPath), this) && bus.registerService(QString::fromLatin1(ServiceName));
}

QString Mpris::playbackStatus() const
{
    if (m_player->playing())
        return QStringLiteral("Playing");
    return m_player->currentIndex() >= 0 ? QStringLiteral("Paused") : QStringLiteral("Stopped");
}

QDBusObjectPath Mpris::currentTrackPath() const
{
    const QString id = m_player->current().value(QStringLiteral("id")).toString();
    if (id.isEmpty())
        return QDBusObjectPath(QStringLiteral("/org/mpris/MediaPlayer2/TrackList/NoTrack"));
    static const QRegularExpression notAllowed(QStringLiteral("[^A-Za-z0-9_]"));
    return QDBusObjectPath(QStringLiteral("/org/mpris/MediaPlayer2/Track/") + QString(id).replace(notAllowed, QStringLiteral("_")));
}

// Every artist of the track (OpenSubsonic's `artists`), or the one `artist` it names.
QStringList Mpris::artists(const QVariantMap &track)
{
    QStringList names;
    for (const QVariant &artist : track.value(QStringLiteral("artists")).toList())
        names.append(artist.toMap().value(QStringLiteral("name")).toString());
    if (names.isEmpty())
        names.append(track.value(QStringLiteral("artist")).toString());
    return names;
}

QVariantMap Mpris::metadata() const
{
    const QVariantMap track = m_player->current();
    if (track.isEmpty())
        return {};
    QVariantMap metadata{
        {QStringLiteral("mpris:trackid"), QVariant::fromValue(currentTrackPath())},
        {QStringLiteral("xesam:title"), track.value(QStringLiteral("title"))},
        {QStringLiteral("xesam:album"), track.value(QStringLiteral("album"))},
        {QStringLiteral("xesam:artist"), artists(track)},
    };
    const qint64 length = m_player->duration() > 0 ? m_player->duration()
                                                   : track.value(QStringLiteral("duration")).toLongLong() * 1000;
    if (length > 0)
        metadata.insert(QStringLiteral("mpris:length"), qlonglong(length * 1000));
    return metadata;
}

void Mpris::playerPropertiesChanged(const QVariantMap &changed)
{
    QDBusMessage signal = QDBusMessage::createSignal(QString::fromLatin1(ObjectPath),
                                                     QStringLiteral("org.freedesktop.DBus.Properties"),
                                                     QStringLiteral("PropertiesChanged"));
    signal << QString::fromLatin1(PlayerInterface) << changed << QStringList();
    QDBusConnection::sessionBus().send(signal);
}

MprisRoot::MprisRoot(Mpris *mpris)
    : QDBusAbstractAdaptor(mpris)
{
}

MprisPlayer::MprisPlayer(Mpris *mpris)
    : QDBusAbstractAdaptor(mpris)
    , m_mpris(mpris)
{
}

qlonglong MprisPlayer::position() const
{
    return m_mpris->player()->position() * 1000;
}

bool MprisPlayer::canGoNext() const
{
    const Player *player = m_mpris->player();
    return player->currentIndex() + 1 < player->queue()->count();
}

bool MprisPlayer::canGoPrevious() const
{
    return m_mpris->player()->currentIndex() >= 0;
}

bool MprisPlayer::canPlay() const
{
    return m_mpris->player()->queue()->count() > 0;
}

void MprisPlayer::Next()
{
    m_mpris->player()->next();
}

void MprisPlayer::Previous()
{
    m_mpris->player()->previous();
}

void MprisPlayer::Pause()
{
    m_mpris->player()->pause();
}

void MprisPlayer::PlayPause()
{
    m_mpris->player()->togglePlay();
}

void MprisPlayer::Stop()
{
    m_mpris->player()->pause();
}

void MprisPlayer::Play()
{
    m_mpris->player()->play();
}

void MprisPlayer::Seek(qlonglong offset)
{
    Player *player = m_mpris->player();
    player->seek(std::max<qint64>(0, player->position() + offset / 1000));
}

void MprisPlayer::SetPosition(const QDBusObjectPath &trackId, qlonglong position)
{
    // Only for the track that plays, as the specification says.
    if (trackId == m_mpris->currentTrackPath())
        m_mpris->player()->seek(position / 1000);
}
