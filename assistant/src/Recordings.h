#pragma once

#include "Utterance.h"

#include <QByteArray>
#include <QElapsedTimer>
#include <QHash>
#include <QObject>

class QProcess;

// Saves what is said, for testing, while that is switched on ("assistant record on"; off
// unless asked for, and remembered). Per press, in ~/.local/share/assistant/recordings:
//
//   <time>.mic.wav   the remote's microphone, as decoded: 16 kHz mono
//   <time>.tv.wav    what the machine played, from TvLeadMs before the press: 48 kHz stereo
//   <time>.json      what was understood, and how the two line up
//
// The machine's sound is the default output's monitor, before the output's volume, so the
// dip isn't in it.
class Recordings : public QObject
{
    Q_OBJECT

public:
    explicit Recordings(QObject *parent = nullptr);
    ~Recordings() override;

    static QString folder();

    bool enabled() const { return m_enabled; }
    void setEnabled(bool enabled);

    // A press: from begin() to end(), and save() once it was understood.
    void begin(int press, const QDateTime &when);
    void microphoneStarted();
    void end(const QByteArray &microphone);
    void save(int press, const Utterance &utterance);
    // Instead of save(): nothing worth keeping.
    void discard(int press);

private:
    struct Clip
    {
        QDateTime when;
        QByteArray microphone;
        QByteArray tv;
        // From the press to the microphone's first packet; -1: none came.
        qint64 microphoneDelayMs = -1;
    };

    void startCapture();
    void stopCapture();
    void captured();

    bool m_enabled = false;
    QProcess *m_capture = nullptr;
    // The machine's sound: the last TvLeadMs of it, or all since the press during one.
    QByteArray m_tv;

    // The press being recorded; 0: none.
    int m_press = 0;
    QElapsedTimer m_sincePress;
    // Presses waiting for save().
    QHash<int, Clip> m_clips;
};
