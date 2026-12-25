#pragma once

#include "Engine.h"
#include "Player.h"
#include "Recordings.h"
#include "SoundDip.h"
#include "TurnEnd.h"
#include "Words.h"

#include <QByteArray>
#include <QDBusContext>
#include <QObject>
#include <QTimer>

#include <memory>

class Answerer;

// What the shell talks to, on the session bus:
//
//   busctl --user introspect local.assistant /local/assistant
//
// One press of the Assistant button is Start, then Audio as it arrives. Listening ends by
// itself when who spoke is silent (TurnEnd), or with Stop; Audio after that is ignored, and
// whoever sends it should stop once the state isn't "listening" any more. The state goes on
// through thinking and speaking back to idle; Heard says what was understood. A new Start cuts
// off whatever the last press was still doing.
class AssistantService : public QObject, protected QDBusContext
{
    Q_OBJECT
    Q_CLASSINFO("D-Bus Interface", "local.assistant")
    // "idle", "listening", "thinking", "speaking".
    Q_PROPERTY(QString State READ state)
    // Whether what is said is saved, for testing (Recordings.h).
    Q_PROPERTY(bool Recording READ recording)

public:
    // `models`: see Engine; and silero_vad.onnx in it, for TurnEnd.
    explicit AssistantService(const QString &models, QObject *parent = nullptr);
    ~AssistantService() override;

    QString state() const { return m_state; }
    bool recording() const { return m_recordings.enabled(); }

public slots:
    Q_SCRIPTABLE void Start();
    // Instead of Start: only the words are wanted (Heard), no answer.
    Q_SCRIPTABLE void Dictate();
    // 16-bit little-endian mono at 16 kHz.
    Q_SCRIPTABLE void Audio(const QByteArray &pcm);
    // Ends the listening at once.
    Q_SCRIPTABLE void Stop();

    Q_SCRIPTABLE void Say(const QString &text);
    // The text and the kind of a clip, as Audio's format. Nothing else: no answer, no dip.
    Q_SCRIPTABLE QString Transcribe(const QByteArray &pcm, QString &kind);
    Q_SCRIPTABLE void SetRecording(bool on);

signals:
    Q_SCRIPTABLE void StateChanged(const QString &state);
    // Kind is "question", "statement" or "unknown". An empty text: nothing was understood.
    Q_SCRIPTABLE void Heard(const QString &text, const QString &kind);
    // The press can't be answered; the reason is for people.
    Q_SCRIPTABLE void Failed(const QString &reason);

private:
    void setState(const QString &state);
    void listen(bool answer);
    // Ends a press with nothing in it.
    void giveUp();
    void understood(int press, const Utterance &utterance, bool loaded);
    void speak(int press, const QString &text);

    Words m_words;
    Engine m_engine;
    std::unique_ptr<Answerer> m_answerer;
    Player m_player;
    SoundDip m_dip;
    Recordings m_recordings;

    QString m_state;
    // Counts presses (and Say); what comes back for an earlier one is dropped.
    int m_press = 0;
    // Whether the press gets an answer, or was only Dictate.
    bool m_answer = true;
    QDateTime m_when;
    QByteArray m_audio;
    TurnEnd m_turnEnd;
    // Ends a press whose sound stops coming (the shell or the remote gone).
    QTimer m_silence;
    // Unloads the models when nobody has spoken for a while.
    QTimer m_unload;
};
