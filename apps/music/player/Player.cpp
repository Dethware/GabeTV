#include "Player.h"

#include "Lyrics.h"
#include "NavidromeClient.h"

#include <QRandomGenerator>
#include <QRegularExpression>

#include <mpv/client.h>

#include <algorithm>

Q_LOGGING_CATEGORY(lcPlayer, "music.player")

namespace {

// A track counts as played once half of it or four minutes have played, whichever is first.
constexpr qint64 PlayedAfterMs = 4 * 60 * 1000;
// previous() within the first seconds of a track goes to the one before.
constexpr qint64 RestartWithinMs = 3000;

// mpv's messages can name the stream's URL, which carries the sign-in.
QString withoutUrls(const QString &message)
{
    static const QRegularExpression url(QStringLiteral("https?://\\S+"));
    return QString(message).replace(url, QStringLiteral("<url>")).trimmed();
}

QString trackId(const QVariant &track)
{
    return track.toMap().value(QStringLiteral("id")).toString();
}

} // namespace

Player::Player(NavidromeClient *client, QObject *parent)
    : QObject(parent)
    , m_client(client)
    , m_lyrics(new Lyrics(this))
{
    m_mpv = mpv_create();
    if (!m_mpv)
        qFatal("mpv_create failed");
    // Sound only: a cover inside a file isn't a video.
    mpv_set_option_string(m_mpv, "vid", "no");
    mpv_set_option_string(m_mpv, "vo", "null");
    mpv_set_option_string(m_mpv, "audio-display", "no");
    // Gapless albums: the next file opens before this one ends.
    mpv_set_option_string(m_mpv, "gapless-audio", "weak");
    mpv_set_option_string(m_mpv, "prefetch-playlist", "yes");
    mpv_set_option_string(m_mpv, "replaygain", "album");
    mpv_set_option_string(m_mpv, "audio-client-name", "Music");
    // Only for trying it where there's no sound server, such as a build container.
    if (const QByteArray output = qgetenv("MUSIC_AUDIO_OUTPUT"); !output.isEmpty())
        mpv_set_option_string(m_mpv, "ao", output.constData());
    if (mpv_initialize(m_mpv) < 0)
        qFatal("mpv_initialize failed");
    mpv_request_log_messages(m_mpv, "warn");

    mpv_observe_property(m_mpv, 0, "playlist-pos", MPV_FORMAT_INT64);
    mpv_observe_property(m_mpv, 0, "time-pos", MPV_FORMAT_DOUBLE);
    mpv_observe_property(m_mpv, 0, "duration", MPV_FORMAT_DOUBLE);
    mpv_observe_property(m_mpv, 0, "pause", MPV_FORMAT_FLAG);
    mpv_observe_property(m_mpv, 0, "idle-active", MPV_FORMAT_FLAG);

    mpv_set_wakeup_callback(
        m_mpv,
        [](void *player) {
            QMetaObject::invokeMethod(static_cast<Player *>(player), &Player::readEvents, Qt::QueuedConnection);
        },
        this);

    m_saveQueue.setSingleShot(true);
    m_saveQueue.setInterval(2000);
    connect(&m_saveQueue, &QTimer::timeout, this, &Player::saveQueue);
    m_saveWhilePlaying.setInterval(30000);
    connect(&m_saveWhilePlaying, &QTimer::timeout, this, &Player::saveQueue);
}

Player::~Player()
{
    mpv_terminate_destroy(m_mpv);
}

QVariantMap Player::current() const
{
    return m_currentIndex >= 0 && m_currentIndex < m_queue.size() ? m_queue[m_currentIndex].toMap() : QVariantMap{};
}

void Player::playTracks(const QVariantList &tracks, int start, bool shuffle)
{
    if (tracks.isEmpty())
        return;
    QVariantList queue = tracks;
    if (shuffle) {
        std::shuffle(queue.begin(), queue.end(), *QRandomGenerator::global());
        start = 0;
    }
    load(queue, std::clamp(start, 0, int(queue.size()) - 1), false);
}

void Player::load(const QVariantList &tracks, int index, bool paused, qint64 startMs)
{
    // Stopping clears mpv's playlist; its events about that come after the new queue is in.
    command({"stop"});
    m_queue = tracks;
    m_currentIndex = -1;
    m_startAt = startMs > 0 ? startMs : -1;
    emit queueChanged();
    emit currentChanged();

    int flag = paused ? 1 : 0;
    mpv_set_property(m_mpv, "pause", MPV_FORMAT_FLAG, &flag);
    for (const QVariant &track : tracks)
        command({"loadfile", m_client->streamUrl(trackId(track)).toEncoded(), "append"});
    int64_t position = index;
    mpv_set_property(m_mpv, "playlist-pos", MPV_FORMAT_INT64, &position);
    saveQueueSoon();
}

void Player::jumpTo(int index)
{
    if (index < 0 || index >= m_queue.size())
        return;
    int flag = 0;
    mpv_set_property(m_mpv, "pause", MPV_FORMAT_FLAG, &flag);
    int64_t position = index;
    mpv_set_property(m_mpv, "playlist-pos", MPV_FORMAT_INT64, &position);
}

void Player::play()
{
    // At the end of the queue mpv is idle: play the last track again.
    if (m_idle) {
        jumpTo(std::max(m_currentIndex, 0));
        return;
    }
    int flag = 0;
    mpv_set_property(m_mpv, "pause", MPV_FORMAT_FLAG, &flag);
}

void Player::pause()
{
    int flag = 1;
    mpv_set_property(m_mpv, "pause", MPV_FORMAT_FLAG, &flag);
}

void Player::togglePlay()
{
    if (m_playing)
        pause();
    else
        play();
}

void Player::next()
{
    if (m_currentIndex + 1 < m_queue.size())
        jumpTo(m_currentIndex + 1);
}

void Player::previous()
{
    if (m_position > RestartWithinMs || m_currentIndex <= 0)
        seek(0);
    else
        jumpTo(m_currentIndex - 1);
}

void Player::seek(qint64 positionMs)
{
    if (m_currentIndex < 0 || m_idle)
        return;
    m_seeking = true;
    command({"seek", QByteArray::number(positionMs / 1000.0, 'f', 3), "absolute"});
}

void Player::restoreQueue()
{
    m_client->loadQueue([this](const QVariantList &tracks, const QString &currentId, qint64 positionMs) {
        // Something chosen meanwhile wins.
        if (tracks.isEmpty() || !m_queue.isEmpty())
            return;
        const auto current = std::find_if(tracks.begin(), tracks.end(),
                                          [&](const QVariant &track) { return trackId(track) == currentId; });
        const int index = current == tracks.end() ? 0 : int(current - tracks.begin());
        qCInfo(lcPlayer) << "restored a queue of" << tracks.size() << "tracks at" << index;
        load(tracks, index, true, positionMs);
    });
}

void Player::readEvents()
{
    while (true) {
        const mpv_event *event = mpv_wait_event(m_mpv, 0);
        switch (event->event_id) {
        case MPV_EVENT_NONE:
            return;
        case MPV_EVENT_PROPERTY_CHANGE:
            propertyChanged(*static_cast<mpv_event_property *>(event->data));
            break;
        case MPV_EVENT_FILE_LOADED:
            if (m_startAt >= 0) {
                const qint64 startAt = std::exchange(m_startAt, -1);
                command({"seek", QByteArray::number(startAt / 1000.0, 'f', 3), "absolute"});
            }
            break;
        case MPV_EVENT_PLAYBACK_RESTART:
            if (std::exchange(m_seeking, false))
                emit seeked(m_position);
            break;
        case MPV_EVENT_END_FILE: {
            const auto *end = static_cast<mpv_event_end_file *>(event->data);
            if (end->reason == MPV_END_FILE_REASON_ERROR)
                qCWarning(lcPlayer) << "a track didn't play:" << mpv_error_string(end->error);
            break;
        }
        case MPV_EVENT_LOG_MESSAGE: {
            const auto *message = static_cast<mpv_event_log_message *>(event->data);
            qCWarning(lcPlayer).noquote() << "mpv" << message->prefix << withoutUrls(QString::fromUtf8(message->text));
            break;
        }
        default:
            break;
        }
    }
}

void Player::propertyChanged(const mpv_event_property &property)
{
    const QByteArray name(property.name);
    const bool known = property.format != MPV_FORMAT_NONE;

    if (name == "playlist-pos") {
        const int index = known ? int(*static_cast<int64_t *>(property.data)) : -1;
        // -1 at the end of the queue, or while a new one goes in: the last track stays current.
        if (index >= 0)
            setCurrentIndex(index);
    } else if (name == "time-pos") {
        m_position = known ? qint64(*static_cast<double *>(property.data) * 1000) : 0;
        emit positionChanged();
        m_lyrics->setPosition(m_position);
        if (!m_reported && m_duration > 0 && m_position >= std::min(m_duration / 2, PlayedAfterMs)) {
            m_reported = true;
            m_client->reportPlayed(trackId(current()));
        }
    } else if (name == "duration") {
        m_duration = known ? qint64(*static_cast<double *>(property.data) * 1000) : 0;
        emit durationChanged();
    } else if (name == "pause") {
        m_paused = known && *static_cast<int *>(property.data);
        updatePlaying();
        if (m_paused)
            saveQueueSoon();
    } else if (name == "idle-active") {
        m_idle = known && *static_cast<int *>(property.data);
        updatePlaying();
    }
}

void Player::setCurrentIndex(int index)
{
    if (index == m_currentIndex)
        return;
    m_currentIndex = index;
    m_announced = false;
    m_reported = false;
    m_position = 0;
    emit currentChanged();
    emit positionChanged();

    m_lyrics->clear();
    const QString id = trackId(current());
    if (!id.isEmpty()) {
        m_client->lyrics(id, [this, id](const QJsonObject &lyricsList) {
            if (trackId(current()) == id)
                m_lyrics->setLyricsList(lyricsList);
        });
    }
    updatePlaying();
    saveQueueSoon();
}

void Player::updatePlaying()
{
    const bool playing = !m_paused && !m_idle && m_currentIndex >= 0;
    if (playing && !m_announced) {
        m_announced = true;
        m_client->reportPlaying(trackId(current()));
    }
    if (playing == m_playing)
        return;
    m_playing = playing;
    if (playing)
        m_saveWhilePlaying.start();
    else
        m_saveWhilePlaying.stop();
    emit playingChanged();
}

void Player::saveQueueSoon()
{
    m_saveQueue.start();
}

void Player::saveQueue()
{
    QStringList ids;
    ids.reserve(m_queue.size());
    for (const QVariant &track : std::as_const(m_queue))
        ids.append(trackId(track));
    m_client->saveQueue(ids, trackId(current()), m_position);
}

void Player::command(std::initializer_list<QByteArray> arguments)
{
    std::vector<const char *> args;
    for (const QByteArray &argument : arguments)
        args.push_back(argument.constData());
    args.push_back(nullptr);
    if (const int error = mpv_command(m_mpv, args.data()); error < 0)
        qCWarning(lcPlayer) << "mpv" << arguments.begin()->constData() << "failed:" << mpv_error_string(error);
}
