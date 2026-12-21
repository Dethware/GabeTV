#pragma once

#include "ImaAdpcm.h"

#include <QDBusMessage>
#include <QList>
#include <QObject>
#include <QTimer>
#include <QtQml/qqmlregistration.h>

// The remote's Assistant button and microphone, through its Android TV Voice service
// (GATT service ab5e0001-…), read over bluez D-Bus without root.
//
// On subscribing, the shell sends GET_CAPS asking for the press-to-talk model. Then a press of
// Assistant gives: control `04 01 02 <stream>` (audio start) and audio packets, until the shell
// sends MIC_CLOSE (stopListening()) and gets control `00 00` (audio stop). The remote doesn't
// tell when the button is let go. Without a valid GET_CAPS its behaviour depends on what the
// last host asked for (an invalid model makes it ignore the button).
//
// Not the hold-to-talk model, which stops the sound when the button is let go: people do that
// during the last word, and the button's click falls into it.
//
// Audio: IMA ADPCM, 16 kHz mono, packets of 128 or 160 bytes (the remote's choice) without
// headers, high nibble first (see ImaAdpcm.h). Decoded while listening and passed on by
// audio(); `level` is the loudness of the latest packet. What becomes of it, and when it is
// enough, is AssistantClient's.
class RemoteAssistant : public QObject
{
    Q_OBJECT
    QML_ELEMENT

    Q_PROPERTY(bool connected READ connected NOTIFY connectedChanged)
    Q_PROPERTY(bool listening READ listening NOTIFY listeningChanged)
    Q_PROPERTY(qreal level READ level NOTIFY levelChanged)

public:
    explicit RemoteAssistant(QObject *parent = nullptr);

    // Subscribed to a remote's voice service.
    bool connected() const { return !m_controlPath.isEmpty(); }
    bool listening() const { return m_listening; }
    // 0..1, smoothed.
    qreal level() const { return m_level; }

    // Closes the remote's microphone.
    void stopListening();

signals:
    void connectedChanged();
    void listeningChanged();
    void levelChanged();
    // While listening: 16-bit mono at 16 kHz, a packet (16 or 20 ms) at a time.
    void audio(const QByteArray &pcm);

private slots:
    void propertiesChanged(const QDBusMessage &message);

private:
    void subscribe();
    void startNotifications(const QString &device, const QString &name, const QString &command,
                            const QString &control, const QString &audio);
    void unsubscribe();
    // To the remote, without an answer.
    void send(const QByteArray &command);
    void handleControl(const QByteArray &value);
    void handleAudio(const QByteArray &value);
    void setListening(bool listening);
    void decay();

    QString m_devicePath;
    QString m_commandPath;
    QString m_controlPath;
    QString m_audioPath;
    bool m_subscribing = false;
    bool m_listening = false;
    // The remote's number for the sound it is sending, which closing it asks for.
    char m_stream = 0;
    qreal m_level = 0;
    QTimer m_retry;
    QTimer m_decay;
    // Closes the microphone should nobody else.
    QTimer m_limit;

    ImaAdpcmDecoder m_decoder;
    // Samples since the button went down, for the log.
    qsizetype m_received = 0;
};
