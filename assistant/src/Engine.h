#pragma once

#include "Recognizer.h"
#include "Voice.h"

#include <QObject>
#include <QThread>

#include <functional>

// The models, on a thread of their own, one request at a time in the order asked. Results
// come back on the thread the Engine lives on.
class Engine : public QObject
{
    Q_OBJECT

public:
    // `models`: the folder with parakeet/ and glados/.
    explicit Engine(const QString &models, QObject *parent = nullptr);
    ~Engine() override;

    // Ahead of time, so that the next request needn't wait for it. `voice`: also load TTS;
    // Dictate skips it.
    void load(bool voice);
    void unload();

    // `loaded` false: the model couldn't be loaded.
    void recognize(const QList<qint16> &samples, const Words::Expected &expected,
                   std::function<void(const Utterance &, bool loaded)> done);
    void say(const QString &text, std::function<void(const Speech &)> done);

private:
    QThread m_thread;
    // Lives on m_thread; what runs there is posted to it.
    QObject m_worker;
    Recognizer m_recognizer;
    Voice m_voice;
};
