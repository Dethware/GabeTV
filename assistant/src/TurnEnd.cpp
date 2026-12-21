#include "TurnEnd.h"

#include "Recognizer.h"

#include <QElapsedTimer>
#include <QFileInfo>
#include <QLoggingCategory>

#include <sherpa-onnx/c-api/c-api.h>

#include <algorithm>
#include <array>
#include <cmath>

Q_LOGGING_CATEGORY(lcTurnEnd, "assistant.turnend")

namespace {

// The numbers were tried on recordings from the remote with music and voices mixed in: the
// log, "Tap, then talk".
constexpr int SilenceMs = 800;
constexpr int NobodyMs = 5000;

// What Silero works on: 32 ms.
constexpr int WindowSamples = 512;
constexpr float SpeechThreshold = 0.3f;
// It misses quiet speech otherwise; clipping doesn't disturb it.
constexpr float DetectorGain = 10;
constexpr float DetectorSilenceSeconds = 0.1f;
constexpr float DetectorSpeechSeconds = 0.1f;
constexpr float DetectorMaximumSeconds = 60;

// The voice's level is one that three windows in a row reach: the button's click is shorter.
constexpr int SustainedWindows = 3;
// Quieter than this isn't somebody speaking into the remote.
constexpr float QuietestVoiceDb = -55;
constexpr float BelowVoiceDb = 15;

constexpr int windowsIn(int ms)
{
    return ms * Recognizer::SampleRate / 1000 / WindowSamples;
}

float levelOf(const float *samples)
{
    float mean = 0;
    for (int i = 0; i < WindowSamples; ++i)
        mean += samples[i] / WindowSamples;
    float power = 0;
    for (int i = 0; i < WindowSamples; ++i)
        power += (samples[i] - mean) * (samples[i] - mean) / WindowSamples;
    return 10 * std::log10(power + 1e-12f);
}

} // namespace

void TurnEnd::Deleter::operator()(const SherpaOnnxVoiceActivityDetector *detector) const
{
    SherpaOnnxDestroyVoiceActivityDetector(detector);
}

TurnEnd::TurnEnd(const QString &model)
    : m_model(model)
{
}

TurnEnd::~TurnEnd() = default;

bool TurnEnd::start()
{
    m_state = State::Waiting;
    m_pending.clear();
    m_levels.clear();
    m_windows = 0;
    m_lastSpeech = 0;
    m_voice = QuietestVoiceDb;
    if (m_detector) {
        SherpaOnnxVoiceActivityDetectorReset(m_detector.get());
        SherpaOnnxVoiceActivityDetectorClear(m_detector.get());
        return true;
    }

    if (!QFileInfo::exists(m_model)) {
        qCWarning(lcTurnEnd) << "missing" << m_model;
        return false;
    }
    QElapsedTimer timer;
    timer.start();
    const QByteArray model = QFile::encodeName(m_model);
    SherpaOnnxVadModelConfig config = {};
    config.silero_vad.model = model.constData();
    config.silero_vad.threshold = SpeechThreshold;
    config.silero_vad.min_silence_duration = DetectorSilenceSeconds;
    config.silero_vad.min_speech_duration = DetectorSpeechSeconds;
    config.silero_vad.max_speech_duration = DetectorMaximumSeconds;
    config.silero_vad.window_size = WindowSamples;
    config.sample_rate = Recognizer::SampleRate;
    config.num_threads = 1;
    config.provider = "cpu";
    m_detector.reset(SherpaOnnxCreateVoiceActivityDetector(&config, DetectorMaximumSeconds));
    if (!m_detector) {
        qCWarning(lcTurnEnd) << "can't load" << m_model;
        return false;
    }
    qCInfo(lcTurnEnd) << "loaded in" << timer.elapsed() << "ms";
    return true;
}

TurnEnd::State TurnEnd::feed(const QList<qint16> &samples)
{
    if (!m_detector)
        return m_state;
    for (const qint16 sample : samples)
        m_pending.append(float(sample) / 32768);
    qsizetype at = 0;
    for (; at + WindowSamples <= m_pending.size(); at += WindowSamples) {
        if (m_state == State::Waiting || m_state == State::Speaking)
            window(m_pending.constData() + at);
    }
    m_pending.remove(0, at);
    return m_state;
}

void TurnEnd::window(const float *samples)
{
    ++m_windows;
    std::array<float, WindowSamples> louder;
    std::transform(samples, samples + WindowSamples, louder.begin(),
                   [](float sample) { return std::clamp(sample * DetectorGain, -1.0f, 1.0f); });
    SherpaOnnxVoiceActivityDetectorAcceptWaveform(m_detector.get(), louder.data(), WindowSamples);
    const bool speech = SherpaOnnxVoiceActivityDetectorDetected(m_detector.get());
    // The stretches it cuts out aren't used; don't let them pile up.
    while (!SherpaOnnxVoiceActivityDetectorEmpty(m_detector.get()))
        SherpaOnnxVoiceActivityDetectorPop(m_detector.get());

    const float level = levelOf(samples);
    m_levels.append(level);
    if (m_levels.size() > SustainedWindows)
        m_levels.removeFirst();

    if (speech && m_levels.size() == SustainedWindows) {
        const float sustained = *std::min_element(m_levels.cbegin(), m_levels.cend());
        if (m_state == State::Waiting && sustained > QuietestVoiceDb) {
            m_state = State::Speaking;
            m_voice = sustained;
        } else if (m_state == State::Speaking) {
            m_voice = std::max(m_voice, sustained);
        }
        if (m_state == State::Speaking && level >= m_voice - BelowVoiceDb)
            m_lastSpeech = m_windows;
    }

    if (m_state == State::Speaking && m_windows - m_lastSpeech >= windowsIn(SilenceMs))
        m_state = State::Finished;
    else if (m_state == State::Waiting && m_windows >= windowsIn(NobodyMs))
        m_state = State::Nobody;
    if (m_state == State::Finished || m_state == State::Nobody) {
        qCInfo(lcTurnEnd) << (m_state == State::Finished ? "finished" : "nobody spoke") << "after"
                          << m_windows * WindowSamples / double(Recognizer::SampleRate) << "s, voice at" << m_voice << "dB";
    }
}
