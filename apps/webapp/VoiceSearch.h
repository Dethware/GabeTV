#pragma once

#include <QDBusAbstractAdaptor>
#include <QObject>
#include <QString>
#include <QTimer>
#include <QtQml/qqmlregistration.h>

// Searching the site by voice. The shell has the remote's microphone and the voice assistant
// (shell/assistant); for an app whose app.json says voiceSearch it hands the words over
// here instead of having them answered. The site's search() does the rest.
//
// On the session bus, next to MediaKind:
//
//   busctl --user call local.webapp.youtube /local/webapp/voice local.webapp.Voice Search s "words"
//
// Methods Listening(b): the microphone is open or closed again; Search(s): what was said;
// Message(s): something for the viewer to read, such as why there is nothing to search for.
class VoiceSearch : public QObject
{
    Q_OBJECT
    QML_ELEMENT
    QML_UNCREATABLE("Made by main.cpp for the site")

    Q_PROPERTY(bool listening READ listening NOTIFY listeningChanged)
    // To show now; empty again after a moment.
    Q_PROPERTY(QString message READ message NOTIFY messageChanged)

public:
    explicit VoiceSearch(QObject *parent = nullptr);

    bool listening() const { return m_listening; }
    void setListening(bool listening);
    QString message() const { return m_message; }
    Q_INVOKABLE void showMessage(const QString &message);

signals:
    void listeningChanged();
    void messageChanged();
    // Search() over the bus.
    void searchRequested(const QString &text);

private:
    bool m_listening = false;
    QString m_message;
    // Takes the message away.
    QTimer m_hide;
    // Should the shell go away while it listens.
    QTimer m_limit;
};

// VoiceSearch on the bus, under the names D-Bus uses (QML can't take names with a capital).
class VoiceSearchAdaptor : public QDBusAbstractAdaptor
{
    Q_OBJECT
    Q_CLASSINFO("D-Bus Interface", "local.webapp.Voice")

public:
    explicit VoiceSearchAdaptor(VoiceSearch *voice)
        : QDBusAbstractAdaptor(voice)
        , m_voice(voice)
    {
    }

public slots:
    void Listening(bool on) { m_voice->setListening(on); }
    void Search(const QString &text) { emit m_voice->searchRequested(text); }
    void Message(const QString &text) { m_voice->showMessage(text); }

private:
    VoiceSearch *m_voice;
};
