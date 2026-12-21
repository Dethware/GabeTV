#pragma once

#include <QList>
#include <QString>

#include <cstdint>
#include <memory>
#include <vector>

struct SherpaOnnxOfflineTts;

// 16-bit mono sound.
struct Speech
{
    QList<qint16> samples;
    int sampleRate = 0;
};

// Text to speech in GLaDOS's voice: a Piper model through sherpa-onnx, on the CPU. Blocking;
// the Engine runs it on its own thread.
//
// The model was trained on espeak-ng's phonemes, so the pronunciation comes from the
// espeak-ng program, which SteamOS has. Without it sherpa-onnx's word list is used, which
// knows no numbers and only the names in it.
class Voice
{
public:
    // `folder`: the model's (en_US-glados.onnx, tokens.txt, lexicon-en-us.txt).
    explicit Voice(const QString &folder);
    ~Voice();

    bool load();
    void unload();

    // Loads first if needed. No samples: it couldn't be said.
    Speech say(const QString &text);

private:
    struct Deleter
    {
        void operator()(const SherpaOnnxOfflineTts *tts) const;
    };

    QString m_folder;
    std::unique_ptr<const SherpaOnnxOfflineTts, Deleter> m_tts;
};
