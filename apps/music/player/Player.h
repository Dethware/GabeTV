#pragma once

#include <QLoggingCategory>
#include <QObject>
#include <QTimer>
#include <QVariantList>
#include <QVariantMap>
#include <QtQml/qqmlregistration.h>

class Lyrics;
class NavidromeClient;
struct mpv_handle;
struct mpv_event_property;

Q_DECLARE_LOGGING_CATEGORY(lcPlayer)

// Plays the queue with libmpv, sound only (DEVELOPMENT.md, The player). The queue is mpv's
// playlist of stream URLs; the tracks' details (the API's track objects) are kept here beside
// it for QML and MPRIS.
//
// It also tells Navidrome what plays (now playing, then a play once half or four minutes of a
// track have played) and saves the queue there, and loads the saved one at start, paused.
// The queue is saved when it changes, when playback pauses and every half minute while it
// plays, never on quitting: the service may be stopped any time, and hashing the sign-in
// while the application quits crashed (the log, "The music player works").
class Player : public QObject
{
    Q_OBJECT
    QML_ELEMENT
    QML_UNCREATABLE("Created by main.cpp")

    Q_PROPERTY(QVariantList queue READ queue NOTIFY queueChanged)
    Q_PROPERTY(int currentIndex READ currentIndex NOTIFY currentChanged)
    Q_PROPERTY(QVariantMap current READ current NOTIFY currentChanged)
    Q_PROPERTY(bool playing READ playing NOTIFY playingChanged)
    // Milliseconds.
    Q_PROPERTY(qint64 position READ position NOTIFY positionChanged)
    Q_PROPERTY(qint64 duration READ duration NOTIFY durationChanged)
    Q_PROPERTY(Lyrics *lyrics READ lyrics CONSTANT)

public:
    explicit Player(NavidromeClient *client, QObject *parent = nullptr);
    ~Player() override;

    QVariantList queue() const { return m_queue; }
    int currentIndex() const { return m_currentIndex; }
    QVariantMap current() const;
    bool playing() const { return m_playing; }
    qint64 position() const { return m_position; }
    qint64 duration() const { return m_duration; }
    Lyrics *lyrics() const { return m_lyrics; }

    // Replaces the queue with `tracks` and plays from `start`; shuffled, from the first of the
    // shuffled order.
    Q_INVOKABLE void playTracks(const QVariantList &tracks, int start, bool shuffle = false);
    Q_INVOKABLE void jumpTo(int index);

    Q_INVOKABLE void play();
    Q_INVOKABLE void pause();
    Q_INVOKABLE void togglePlay();
    Q_INVOKABLE void next();
    // To the start of the track, or within its first three seconds to the one before.
    Q_INVOKABLE void previous();
    Q_INVOKABLE void seek(qint64 positionMs);

    // The saved queue from Navidrome, paused at where it was. Called once at start.
    void restoreQueue();

signals:
    void queueChanged();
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
    // Gives mpv the queue as its playlist, to start at `index`, paused or not.
    void load(const QVariantList &tracks, int index, bool paused, qint64 startMs = 0);
    void setCurrentIndex(int index);
    void updatePlaying();
    void saveQueueSoon();
    void saveQueue();
    void command(std::initializer_list<QByteArray> arguments);

    NavidromeClient *m_client;
    Lyrics *m_lyrics;
    mpv_handle *m_mpv = nullptr;

    QVariantList m_queue;
    int m_currentIndex = -1;
    bool m_playing = false;
    bool m_paused = false;
    bool m_idle = true;
    qint64 m_position = 0;
    qint64 m_duration = 0;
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
