#include "Engine.h"

#include <QLoggingCategory>

#include <malloc.h>

Q_LOGGING_CATEGORY(lcEngine, "assistant.engine")

Engine::Engine(const QString &models, QObject *parent)
    : QObject(parent)
    , m_recognizer(models + QStringLiteral("/parakeet"))
    , m_voice(models + QStringLiteral("/glados"))
{
    m_worker.moveToThread(&m_thread);
    m_thread.start();
}

Engine::~Engine()
{
    m_thread.quit();
    m_thread.wait();
}

void Engine::load(bool voice)
{
    QMetaObject::invokeMethod(&m_worker, [this, voice] {
        m_recognizer.load();
        if (voice)
            m_voice.load();
    });
}

void Engine::unload()
{
    QMetaObject::invokeMethod(&m_worker, [this] {
        m_recognizer.unload();
        m_voice.unload();
        // Otherwise glibc keeps much of it for the next time.
        malloc_trim(0);
        qCInfo(lcEngine) << "models unloaded";
    });
}

void Engine::recognize(const QList<qint16> &samples, const Words::Expected &expected,
                       std::function<void(const Utterance &, bool)> done)
{
    QMetaObject::invokeMethod(&m_worker, [this, samples, expected, done = std::move(done)] {
        const bool loaded = m_recognizer.load();
        const Utterance utterance = m_recognizer.recognize(samples, expected);
        QMetaObject::invokeMethod(this, [utterance, loaded, done] { done(utterance, loaded); });
    });
}

void Engine::say(const QString &text, std::function<void(const Speech &)> done)
{
    QMetaObject::invokeMethod(&m_worker, [this, text, done = std::move(done)] {
        const Speech speech = m_voice.say(text);
        QMetaObject::invokeMethod(this, [speech, done] { done(speech); });
    });
}
