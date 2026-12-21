#include "Voice.h"

#include <QElapsedTimer>
#include <QFileInfo>
#include <QLoggingCategory>
#include <QProcess>
#include <QRegularExpression>
#include <QStandardPaths>

#include <sherpa-onnx/c-api/c-api.h>

#include <algorithm>

Q_LOGGING_CATEGORY(lcVoice, "assistant.voice")

namespace {

constexpr int Threads = 4;
constexpr int EspeakTimeoutMs = 2000;

// The phonemes of a piece of text without punctuation, or empty.
QString espeak(const QString &text)
{
    QProcess process;
    process.start(QStringLiteral("espeak-ng"),
                  {QStringLiteral("-q"), QStringLiteral("--ipa"), QStringLiteral("-v"), QStringLiteral("en-us"),
                   QStringLiteral("--stdin")});
    // Without a line end it drops the last letter.
    process.write(text.toUtf8() + '\n');
    process.closeWriteChannel();
    if (!process.waitForFinished(EspeakTimeoutMs) || process.exitCode() != 0) {
        process.kill();
        process.waitForFinished(EspeakTimeoutMs);
        return {};
    }
    QString phonemes = QString::fromUtf8(process.readAllStandardOutput()).simplified();
    // Marks where a word is said as in another language: "(fr)…(en-us)".
    static const QRegularExpression language(QStringLiteral("\\([a-z-]+\\)"));
    return phonemes.remove(language);
}

// The text as phonemes with its punctuation, one list per sentence, as Piper does it:
// espeak-ng drops the punctuation, which the voice needs for its pauses and melody.
std::vector<std::vector<int32_t>> phonemize(const QString &text)
{
    // Punctuation counts at the end of a word only: not in "3.5" or "21:30".
    static const QRegularExpression clause(QStringLiteral("(.+?)(?:([.!?,;:])[.!?,;:]*(?=\\s|$)|$)"),
                                           QRegularExpression::DotMatchesEverythingOption);
    std::vector<std::vector<int32_t>> sentences(1);
    for (const QRegularExpressionMatch &match : clause.globalMatch(text.simplified())) {
        const QString phonemes = espeak(match.captured(1));
        if (phonemes.isEmpty())
            continue;
        const QString mark = match.captured(2);
        std::vector<int32_t> &sentence = sentences.back();
        if (!sentence.empty())
            sentence.push_back(' ');
        for (const char32_t codepoint : (phonemes + mark).normalized(QString::NormalizationForm_D).toUcs4())
            sentence.push_back(int32_t(codepoint));
        if (mark == u'.' || mark == u'!' || mark == u'?')
            sentences.emplace_back();
    }
    if (sentences.back().empty())
        sentences.pop_back();
    return sentences;
}

} // namespace

void Voice::Deleter::operator()(const SherpaOnnxOfflineTts *tts) const
{
    SherpaOnnxDestroyOfflineTts(tts);
}

Voice::Voice(const QString &folder)
    : m_folder(folder)
{
}

Voice::~Voice() = default;

bool Voice::load()
{
    if (m_tts)
        return true;
    const QByteArray model = QFile::encodeName(m_folder + QStringLiteral("/en_US-glados.onnx"));
    const QByteArray tokens = QFile::encodeName(m_folder + QStringLiteral("/tokens.txt"));
    const QByteArray lexicon = QFile::encodeName(m_folder + QStringLiteral("/lexicon-en-us.txt"));
    for (const QByteArray &file : {model, tokens, lexicon}) {
        if (!QFileInfo::exists(QFile::decodeName(file))) {
            qCWarning(lcVoice) << "missing" << file;
            return false;
        }
    }

    QElapsedTimer timer;
    timer.start();
    SherpaOnnxOfflineTtsConfig config = {};
    config.model.vits.model = model.constData();
    config.model.vits.tokens = tokens.constData();
    config.model.vits.lexicon = lexicon.constData();
    // Piper's defaults.
    config.model.vits.noise_scale = 0.667f;
    config.model.vits.noise_scale_w = 0.8f;
    config.model.vits.length_scale = 1;
    config.model.num_threads = Threads;
    config.model.provider = "cpu";
    config.max_num_sentences = 1;
    m_tts.reset(SherpaOnnxCreateOfflineTts(&config));
    if (!m_tts) {
        qCWarning(lcVoice) << "can't load the voice in" << m_folder;
        return false;
    }
    qCInfo(lcVoice) << "loaded in" << timer.elapsed() << "ms";
    return true;
}

void Voice::unload()
{
    m_tts.reset();
}

Speech Voice::say(const QString &text)
{
    Speech speech;
    if (text.trimmed().isEmpty() || !load())
        return speech;

    QElapsedTimer timer;
    timer.start();
    SherpaOnnxGenerationConfig config = {};
    config.speed = 1;
    config.silence_scale = 0.2f;

    std::vector<int32_t> codepoints;
    std::vector<int32_t> lengths;
    if (QStandardPaths::findExecutable(QStringLiteral("espeak-ng")).isEmpty()) {
        qCWarning(lcVoice) << "no espeak-ng: using the word list";
    } else {
        for (const std::vector<int32_t> &sentence : phonemize(text)) {
            codepoints.insert(codepoints.end(), sentence.begin(), sentence.end());
            lengths.push_back(int32_t(sentence.size()));
        }
    }
    if (!lengths.empty()) {
        config.phoneme_codepoints = codepoints.data();
        config.phoneme_codepoints_lens = lengths.data();
        config.phoneme_codepoints_num_sentences = int32_t(lengths.size());
    }

    const QByteArray utf8 = text.toUtf8();
    const SherpaOnnxGeneratedAudio *audio =
        SherpaOnnxOfflineTtsGenerateWithConfig(m_tts.get(), utf8.constData(), &config, nullptr, nullptr);
    if (!audio) {
        qCWarning(lcVoice) << "couldn't say it";
        return speech;
    }
    speech.sampleRate = audio->sample_rate;
    speech.samples.resize(audio->n);
    std::transform(audio->samples, audio->samples + audio->n, speech.samples.begin(),
                   [](float sample) { return qint16(std::clamp(sample, -1.0f, 1.0f) * 32767); });
    SherpaOnnxDestroyOfflineTtsGeneratedAudio(audio);
    if (speech.sampleRate > 0) {
        qCInfo(lcVoice) << speech.samples.size() / double(speech.sampleRate) << "s made in" << timer.elapsed()
                        << "ms";
    }
    return speech;
}
