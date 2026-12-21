#pragma once

#include "Utterance.h"
#include "Words.h"

#include <QList>
#include <QSet>

#include <memory>

struct SherpaOnnxOfflineRecognizer;

// Speech to text: Parakeet Ultra through sherpa-onnx, on the CPU. Blocking; the Engine runs
// it on its own thread.
class Recognizer
{
public:
    static constexpr int SampleRate = 16000;

    // `folder`: the model's (encoder, decoder, joiner, tokens.txt).
    explicit Recognizer(const QString &folder);
    ~Recognizer();

    // Takes over a second and a gigabyte of memory. False: it can't be loaded.
    bool load();
    void unload();

    // Text and kind; loads first if needed. In doubt it writes one of the expected words.
    Utterance recognize(const QList<qint16> &samples, const Words::Expected &expected);

private:
    struct Deleter
    {
        void operator()(const SherpaOnnxOfflineRecognizer *recognizer) const;
    };

    // As sherpa-onnx takes them: "weather :2/Weather :2".
    QByteArray hotwords(const Words::Expected &expected) const;

    QString m_folder;
    // What the model can write.
    QSet<char32_t> m_letters;
    std::unique_ptr<const SherpaOnnxOfflineRecognizer, Deleter> m_recognizer;
};
