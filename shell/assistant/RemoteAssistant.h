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
// On subscribing, the shell sends GET_CAPS asking for the hold-to-talk model. Then holding
// Assistant gives: control `04 03 02 <stream>` (audio start), audio packets (160 bytes, ~40/s),
// and on release control `00 02` (audio stop). Without a valid GET_CAPS the remote's behaviour
// depends on what the last host asked for (an invalid model makes it ignore the button).
//
// Audio: IMA ADPCM, 16 kHz mono, 160-byte packets without headers, high nibble first (see
// ImaAdpcm.h). Decoded while held and passed on by audio(); `level` is the loudness of the
// latest packet. What becomes of it is AssistantClient's.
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

signals:
    void connectedChanged();
    void listeningChanged();
    void levelChanged();
    // While listening: 16-bit mono at 16 kHz, a packet (20 ms) at a time.
    void audio(const QByteArray &pcm);

private slots:
    void propertiesChanged(const QDBusMessage &message);

private:
    void subscribe();
    void startNotifications(const QString &device, const QString &name, const QString &command,
                            const QString &control, const QString &audio);
    void unsubscribe();
    void handleControl(const QByteArray &value);
    void handleAudio(const QByteArray &value);
    void setListening(bool listening);
    void decay();

    QString m_devicePath;
    QString m_controlPath;
    QString m_audioPath;
    bool m_subscribing = false;
    bool m_listening = false;
    qreal m_level = 0;
    QTimer m_retry;
    QTimer m_decay;

    ImaAdpcmDecoder m_decoder;
    // Samples since the button went down, for the log.
    qsizetype m_received = 0;
};
