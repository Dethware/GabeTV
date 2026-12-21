#include "Recognizer.h"

#include <QElapsedTimer>
#include <QFileInfo>
#include <QLoggingCategory>
#include <QTemporaryFile>

#include <sherpa-onnx/c-api/c-api.h>

#include <algorithm>
#include <cstdlib>
#include <vector>

Q_LOGGING_CATEGORY(lcRecognizer, "assistant.recognizer")

namespace {

// More than this gains little on gabecube's six cores.
constexpr int Threads = 4;

// How many ways to write what was said it follows at once, to find an expected word that
// doesn't lead at first. Takes 0.3 s for a sentence on gabecube, against 0.17 s with one.
constexpr int Paths = 8;

// The Chromecast remote's microphone is quiet (speech peaks at about 7 % of full scale).
constexpr float TargetPeak = 0.7f;
constexpr float MaxGain = 20;

// The model's word pieces in the form sherpa-onnx splits the expected words with: each with a
// score, higher for the more common ones, which come first in tokens.txt.
QByteArray wordPieces(const QByteArray &tokens, QSet<char32_t> *letters)
{
    QByteArray pieces;
    for (const QByteArray &line : tokens.split('\n')) {
        const qsizetype space = line.lastIndexOf(' ');
        if (space <= 0)
            continue;
        const QByteArray piece = line.first(space);
        const bool special = piece.startsWith('<') && piece.endsWith('>');
        pieces += piece + '\t' + (special ? QByteArray("0") : '-' + line.sliced(space + 1).trimmed()) + '\n';
        if (const QList<uint> characters = QString::fromUtf8(piece).toUcs4(); characters.size() == 1)
            letters->insert(characters.first());
    }
    return pieces;
}

// The recognizer writes "?" when the wording makes a question.
Utterance::Kind kindOf(const QString &text)
{
    if (text.endsWith(u'?'))
        return Utterance::Kind::Question;
    if (text.endsWith(u'.') || text.endsWith(u'!'))
        return Utterance::Kind::Statement;
    return Utterance::Kind::Unknown;
}

} // namespace

void Recognizer::Deleter::operator()(const SherpaOnnxOfflineRecognizer *recognizer) const
{
    SherpaOnnxDestroyOfflineRecognizer(recognizer);
}

Recognizer::Recognizer(const QString &folder)
    : m_folder(folder)
{
}

Recognizer::~Recognizer() = default;

bool Recognizer::load()
{
    if (m_recognizer)
        return true;
    const QByteArray encoder = QFile::encodeName(m_folder + QStringLiteral("/encoder.int8.onnx"));
    const QByteArray decoder = QFile::encodeName(m_folder + QStringLiteral("/decoder.int8.onnx"));
    const QByteArray joiner = QFile::encodeName(m_folder + QStringLiteral("/joiner.int8.onnx"));
    const QByteArray tokens = QFile::encodeName(m_folder + QStringLiteral("/tokens.txt"));
    for (const QByteArray &file : {encoder, decoder, joiner, tokens}) {
        if (!QFileInfo::exists(QFile::decodeName(file))) {
            qCWarning(lcRecognizer) << "missing" << file;
            return false;
        }
    }

    // Only read while loading.
    QTemporaryFile pieces;
    QFile tokensFile(QFile::decodeName(tokens));
    m_letters.clear();
    if (!tokensFile.open(QIODevice::ReadOnly) || !pieces.open()
        || pieces.write(wordPieces(tokensFile.readAll(), &m_letters)) < 0 || !pieces.flush()) {
        qCWarning(lcRecognizer) << "can't prepare the word pieces:" << tokensFile.errorString() << pieces.errorString();
        return false;
    }
    const QByteArray piecesPath = QFile::encodeName(pieces.fileName());

    QElapsedTimer timer;
    timer.start();
    SherpaOnnxOfflineRecognizerConfig config = {};
    config.feat_config.sample_rate = SampleRate;
    config.feat_config.feature_dim = 80;
    config.model_config.transducer.encoder = encoder.constData();
    config.model_config.transducer.decoder = decoder.constData();
    config.model_config.transducer.joiner = joiner.constData();
    config.model_config.tokens = tokens.constData();
    config.model_config.model_type = "nemo_transducer";
    config.model_config.num_threads = Threads;
    config.model_config.provider = "cpu";
    config.model_config.modeling_unit = "bpe";
    config.model_config.bpe_vocab = piecesPath.constData();
    config.decoding_method = "modified_beam_search";
    config.max_active_paths = Paths;
    m_recognizer.reset(SherpaOnnxCreateOfflineRecognizer(&config));
    if (!m_recognizer) {
        qCWarning(lcRecognizer) << "can't load the model in" << m_folder;
        return false;
    }
    qCInfo(lcRecognizer) << "loaded in" << timer.elapsed() << "ms";
    return true;
}

void Recognizer::unload()
{
    m_recognizer.reset();
}

QByteArray Recognizer::hotwords(const Words::Expected &expected) const
{
    QByteArray result;
    if (expected.strength <= 0)
        return result;
    for (const QString &word : expected.words) {
        // One it can't write, and sherpa-onnx drops all of them.
        const QList<uint> characters = QString(word).remove(u' ').toUcs4();
        if (!std::all_of(characters.cbegin(), characters.cend(), [this](uint c) { return m_letters.contains(c); }))
            continue;
        if (!result.isEmpty())
            result += '/';
        result += word.toUtf8() + " :" + QByteArray::number(expected.strength);
    }
    return result;
}

Utterance Recognizer::recognize(const QList<qint16> &samples, const Words::Expected &expected)
{
    Utterance utterance;
    if (samples.isEmpty() || !load())
        return utterance;

    int peak = 1;
    for (const qint16 sample : samples)
        peak = std::max(peak, std::abs(int(sample)));
    const float gain = std::min(MaxGain, TargetPeak * 32768 / float(peak));
    std::vector<float> scaled(size_t(samples.size()));
    std::transform(samples.cbegin(), samples.cend(), scaled.begin(),
                   [gain](qint16 sample) { return float(sample) / 32768 * gain; });

    QElapsedTimer timer;
    timer.start();
    const QByteArray words = hotwords(expected);
    const SherpaOnnxOfflineStream *stream = words.isEmpty()
        ? SherpaOnnxCreateOfflineStream(m_recognizer.get())
        : SherpaOnnxCreateOfflineStreamWithHotwords(m_recognizer.get(), words.constData());
    SherpaOnnxAcceptWaveformOffline(stream, SampleRate, scaled.data(), int32_t(scaled.size()));
    SherpaOnnxDecodeOfflineStream(m_recognizer.get(), stream);
    if (const SherpaOnnxOfflineRecognizerResult *result = SherpaOnnxGetOfflineStreamResult(stream)) {
        utterance.text = QString::fromUtf8(result->text).trimmed();
        SherpaOnnxDestroyOfflineRecognizerResult(result);
    }
    SherpaOnnxDestroyOfflineStream(stream);
    utterance.kind = kindOf(utterance.text);
    // Not the words: the journal isn't the place for what people say at home.
    qCInfo(lcRecognizer) << samples.size() / double(SampleRate) << "s of speech:" << utterance.text.size()
                         << "characters," << kindName(utterance.kind) << "in" << timer.elapsed() << "ms, gain" << gain;
    return utterance;
}
