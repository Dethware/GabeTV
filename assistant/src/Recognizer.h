#pragma once

#include "Utterance.h"

#include <QList>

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

    // Text and kind; loads first if needed.
    Utterance recognize(const QList<qint16> &samples);

private:
    struct Deleter
    {
        void operator()(const SherpaOnnxOfflineRecognizer *recognizer) const;
    };

    QString m_folder;
    std::unique_ptr<const SherpaOnnxOfflineRecognizer, Deleter> m_recognizer;
};
