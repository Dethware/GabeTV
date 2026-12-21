#include "AssistantService.h"

#include "Answerer.h"
#include "OpenRequest.h"

#include <QDBusConnection>
#include <QDBusMessage>
#include <QLoggingCategory>

#include <cstring>

Q_LOGGING_CATEGORY(lcService, "assistant.service")

namespace {

const QString Idle = QStringLiteral("idle");
const QString Listening = QStringLiteral("listening");
const QString Thinking = QStringLiteral("thinking");
const QString Speaking = QStringLiteral("speaking");

constexpr qsizetype BytesPerSecond = Recognizer::SampleRate * qsizetype(sizeof(qint16));
// Shorter is a slip of the thumb.
constexpr qsizetype MinimumBytes = BytesPerSecond * 3 / 10;
constexpr qsizetype MaximumBytes = BytesPerSecond * 30;

// The remote sends over 50 packets a second.
constexpr int SilenceMs = 3000;
constexpr int UnloadMs = 5 * 60 * 1000;

QList<qint16> toSamples(const QByteArray &pcm)
{
    QList<qint16> samples(pcm.size() / qsizetype(sizeof(qint16)));
    std::memcpy(samples.data(), pcm.constData(), size_t(samples.size()) * sizeof(qint16));
    return samples;
}

} // namespace

AssistantService::AssistantService(const QString &models, QObject *parent)
    : QObject(parent)
    , m_engine(models)
    , m_answerer(std::make_unique<EchoAnswerer>())
    , m_state(Idle)
    , m_turnEnd(models + QStringLiteral("/silero_vad.onnx"))
{
    m_silence.setSingleShot(true);
    m_silence.setInterval(SilenceMs);
    connect(&m_silence, &QTimer::timeout, this, [this] {
        qCWarning(lcService) << "no more sound from the remote: ending the press";
        Stop();
    });
    m_unload.setSingleShot(true);
    m_unload.setInterval(UnloadMs);
    connect(&m_unload, &QTimer::timeout, &m_engine, &Engine::unload);
    connect(&m_player, &Player::finished, this, [this] { setState(Idle); });
    Words::createFile();
}

AssistantService::~AssistantService()
{
    m_dip.restore();
}

void AssistantService::setState(const QString &state)
{
    if (state == Idle)
        m_unload.start();
    else
        m_unload.stop();
    if (m_state == state)
        return;
    m_state = state;
    emit StateChanged(state);
    // From the press until the answer is over.
    if (state == Idle)
        m_dip.restore();
    else
        m_dip.lower();
}

void AssistantService::SetNames(const QStringList &names)
{
    m_words.setNames(names);
}

void AssistantService::Start()
{
    listen(true);
}

void AssistantService::Dictate()
{
    listen(false);
}

void AssistantService::listen(bool answer)
{
    m_answer = answer;
    m_player.stop();
    ++m_press;
    m_when = QDateTime::currentDateTime();
    m_audio.clear();
    m_silence.start();
    m_recordings.begin(m_press, m_when);
    // While the user speaks, which takes longer.
    m_engine.load();
    setState(Listening);
    if (!m_turnEnd.start()) {
        giveUp();
        emit Failed(tr("The speech model is missing"));
    }
}

void AssistantService::Audio(const QByteArray &pcm)
{
    if (m_state != Listening)
        return;
    if (m_audio.isEmpty())
        m_recordings.microphoneStarted();
    m_audio += pcm;
    m_silence.start();
    switch (m_turnEnd.feed(toSamples(pcm))) {
    case TurnEnd::State::Waiting:
    case TurnEnd::State::Speaking:
        if (m_audio.size() >= MaximumBytes)
            Stop();
        break;
    // The recognizer makes out speech that is too quiet for TurnEnd, and no words in a room
    // where nobody speaks.
    case TurnEnd::State::Nobody:
    case TurnEnd::State::Finished:
        Stop();
        break;
    }
}

void AssistantService::Stop()
{
    if (m_state != Listening)
        return;
    m_silence.stop();
    if (m_audio.size() < MinimumBytes) {
        giveUp();
        return;
    }
    m_recordings.end(m_audio);
    setState(Thinking);
    m_words.reload();
    m_engine.recognize(toSamples(m_audio), m_words.expected(),
                       [this, press = m_press, when = m_when](Utterance utterance, bool loaded) {
        utterance.when = when;
        utterance.text = m_words.corrected(utterance.text);
        understood(press, utterance, loaded);
    });
}

void AssistantService::giveUp()
{
    m_silence.stop();
    m_recordings.end({});
    m_recordings.discard(m_press);
    setState(Idle);
}

void AssistantService::understood(int press, const Utterance &utterance, bool loaded)
{
    m_recordings.save(press, utterance);
    if (press != m_press)
        return;
    if (!loaded) {
        emit Failed(tr("The speech model is missing"));
        setState(Idle);
        return;
    }
    emit Heard(utterance.text, kindName(utterance.kind));
    if (utterance.text.isEmpty() || !m_answer) {
        setState(Idle);
        return;
    }
    const OpenRequest request = findOpenRequest(utterance.text, m_words.namesHeardAs());
    if (!request.name.isEmpty()) {
        emit Open(request.name);
        setState(Idle);
        return;
    }
    if (!request.problem.isEmpty()) {
        speak(press, request.problem);
        return;
    }
    m_answerer->answer(utterance, [this, press](const QString &text) { speak(press, text); });
}

void AssistantService::speak(int press, const QString &text)
{
    if (press != m_press)
        return;
    m_engine.say(text, [this, press](const Speech &speech) {
        if (press != m_press)
            return;
        if (speech.samples.isEmpty()) {
            setState(Idle);
            return;
        }
        setState(Speaking);
        m_player.play(speech);
    });
}

void AssistantService::Say(const QString &text)
{
    if (m_state == Listening) {
        sendErrorReply(QDBusError::Failed, tr("Someone is speaking"));
        return;
    }
    m_player.stop();
    ++m_press;
    setState(Thinking);
    speak(m_press, text);
}

QString AssistantService::Transcribe(const QByteArray &pcm, QString &, QString &)
{
    setDelayedReply(true);
    const QDBusMessage call = message();
    QDBusConnection bus = connection();
    m_words.reload();
    m_engine.recognize(toSamples(pcm), m_words.expected(), [this, call, bus](const Utterance &utterance, bool loaded) mutable {
        const QString text = m_words.corrected(utterance.text);
        const QString opens = findOpenRequest(text, m_words.namesHeardAs()).name;
        bus.send(loaded ? call.createReply(QVariantList{text, kindName(utterance.kind), opens})
                        : call.createErrorReply(QDBusError::Failed, tr("The speech model is missing")));
        if (m_state == Idle)
            m_unload.start();
    });
    return {};
}

void AssistantService::SetRecording(bool on)
{
    m_recordings.setEnabled(on);
}
