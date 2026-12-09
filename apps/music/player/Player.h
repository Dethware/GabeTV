#pragma once

#include <QElapsedTimer>
#include <QLoggingCategory>
#include <QObject>
#include <QTimer>
#include <QVariantList>
#include <QVariantMap>
#include <QtQml/qqmlregistration.h>

class ItemModel;
class Lyrics;
class NavidromeClient;
struct mpv_handle;
struct mpv_event_property;

Q_DECLARE_LOGGING_CATEGORY(lcPlayer)

// Plays the queue with libmpv, sound only (DEVELOPMENT.md, The player). The queue is mpv's
// playlist of stream URLs, and beside it the tracks (the API's track objects) as a model for
// QML and MPRIS; every change to one is made to the other. Each entry carries a number of its
// own (`entry`), so the same track can be in the queue twice and the current one is known
// when entries before it come and go.
//
// It also tells Navidrome what plays (now playing, then a play once half or four minutes of a
// track have played) and saves the queue there, and loads the saved one at start, paused.
// The queue is saved when it changes, when playback pauses and every half minute while it
// plays, never on quitting: the service may be stopped any time, and hashing the sign-in
// while the application quit crashed (the log, "The music player works").
class Player : public QObject
{
    Q_OBJECT
    QML_ELEMENT
    QML_UNCREATABLE("Created by main.cpp")

    Q_PROPERTY(ItemModel *queue READ queue CONSTANT)
    Q_PROPERTY(int currentIndex READ currentIndex NOTIFY currentIndexChanged)
    // The current track; changes only when another track becomes current.
    Q_PROPERTY(QVariantMap current READ current NOTIFY currentChanged)
    Q_PROPERTY(bool playing READ playing NOTIFY playingChanged)
    // Milliseconds; updated a few times a second while it plays.
    Q_PROPERTY(qint64 position READ position NOTIFY positionChanged)
    Q_PROPERTY(qint64 duration READ duration NOTIFY durationChanged)
    Q_PROPERTY(Lyrics *lyrics READ lyrics CONSTANT)

public:
    explicit Player(NavidromeClient *client, QObject *parent = nullptr);
    ~Player() override;

    ItemModel *queue() const { return m_queue; }
    int currentIndex() const { return m_currentIndex; }
    QVariantMap current() const;
    bool playing() const { return m_playing; }
    qint64 position() const { return m_position; }
    qint64 duration() const { return m_duration; }
    Lyrics *lyrics() const { return m_lyrics; }

    // Replaces the queue with `tracks` and plays from `start`; shuffled, from the first of the
    // shuffled order.
    Q_INVOKABLE void playTracks(const QVariantList &tracks, int start, bool shuffle = false);
    // After the current track. Into an empty queue: they play.
    Q_INVOKABLE void playNext(const QVariantList &tracks);
    // At the end of the queue. Into an empty queue: they play.
    Q_INVOKABLE void addToQueue(const QVariantList &tracks);
    // Takes an entry out; the current one: the next one plays (or nothing, at the end).
    Q_INVOKABLE void removeAt(int index);
    // Moves an entry so that it ends up at `to`.
    Q_INVOKABLE void move(int from, int to);
    Q_INVOKABLE void jumpTo(int index);

    Q_INVOKABLE void play();
    Q_INVOKABLE void pause();
    Q_INVOKABLE void togglePlay();
    Q_INVOKABLE void next();
    // To the start of the track, or within its first three seconds to the one before.
    Q_INVOKABLE void previous();
    Q_INVOKABLE void seek(qint64 positionMs);
    // Forward or back by that much, within the track.
    Q_INVOKABLE void seekBy(qint64 deltaMs);

    // The saved queue from Navidrome, paused at where it was. Called once at start.
    void restoreQueue();

signals:
    void currentIndexChanged();
    void currentChanged();
    void playingChanged();
    void positionChanged();
    void durationChanged();
    // A jump in position that isn't playback moving on: a seek (MPRIS's Seeked).
    void seeked(qint64 positionMs);

private:
    // mpv's events, read on Qt's thread after its wakeup callback.
    void readEvents();
    void propertyChanged(const mpv_event_property &property);
    // Replaces the queue, to start at `index`, paused or not.
    void load(const QVariantList &tracks, int index, bool paused, qint64 startMs = 0);
    // Puts tracks into mpv's playlist and the model at `row`.
    void insert(int row, const QVariantList &tracks);
    // The entry mpv plays now, by its index there.
    void setCurrentIndex(int index);
    void updatePlaying();
    void setPosition(qint64 positionMs, bool now);
    void saveQueueSoon();
    void saveQueue();
    void command(std::initializer_list<QByteArray> arguments);

    NavidromeClient *m_client;
    ItemModel *m_queue;
    Lyrics *m_lyrics;
    mpv_handle *m_mpv = nullptr;

    int m_currentIndex = -1;
    // The current entry's own number (QVariantMap "entry"), and the next one to give out.
    qint64 m_currentEntry = -1;
    qint64 m_nextEntry = 0;
    bool m_playing = false;
    bool m_paused = false;
    bool m_idle = true;
    qint64 m_position = 0;
    qint64 m_duration = 0;
    // When positionChanged was last sent.
    QElapsedTimer m_positionSent;
    // Where to go once the current file has loaded: a restored queue's position.
    qint64 m_startAt = -1;
    // A seek was asked for: the next restart of playback is reported as seeked().
    bool m_seeking = false;
    // Whether Navidrome has been told the current track plays, and that it was played.
    bool m_announced = false;
    bool m_reported = false;
    QTimer m_saveQueue;
    QTimer m_saveWhilePlaying;
};
