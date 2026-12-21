#pragma once

#include <QList>
#include <QString>

#include <memory>

struct SherpaOnnxVoiceActivityDetector;

// Hears when somebody has finished speaking: the remote doesn't tell when its button is let
// go, and one taps it before speaking anyway.
//
// Speech is what the Silero detector takes for speech (which leaves out music and the button's
// click) and is about as loud as the loudest so far (which leaves out the voices of a film:
// the remote is nearer to who speaks than the TV is).
class TurnEnd
{
public:
    enum class State {
        // Nobody has spoken yet.
        Waiting,
        Speaking,
        // Spoke, and has been silent since for SilenceMs.
        Finished,
        // Nobody spoke for NobodyMs, or too quietly to tell.
        Nobody,
    };

    // `model`: silero_vad.onnx.
    explicit TurnEnd(const QString &model);
    ~TurnEnd();

    // For a new turn. The first one loads the model (tens of ms). False: it can't be loaded.
    bool start();
    // 16 kHz; any amount at a time.
    State feed(const QList<qint16> &samples);

private:
    struct Deleter
    {
        void operator()(const SherpaOnnxVoiceActivityDetector *detector) const;
    };

    void window(const float *samples);

    QString m_model;
    std::unique_ptr<const SherpaOnnxVoiceActivityDetector, Deleter> m_detector;

    State m_state = State::Waiting;
    // Not yet a whole window.
    QList<float> m_pending;
    // Windows since start(), and at which one there was speech last.
    int m_windows = 0;
    int m_lastSpeech = 0;
    // Levels in dBFS: of the last windows, and the loudest of the voice so far.
    QList<float> m_levels;
    float m_voice = 0;
};
