#include "RemoteAssistant.h"

#include <QDBusArgument>
#include <QDBusConnection>
#include <QDBusMetaType>
#include <QDBusObjectPath>
#include <QDBusPendingCallWatcher>
#include <QDBusPendingReply>
#include <QHash>
#include <QLoggingCategory>

#include <cmath>

Q_LOGGING_CATEGORY(lcAssistant, "tvshell.assistant")

namespace {

using InterfaceMap = QMap<QString, QVariantMap>;
using ObjectMap = QMap<QDBusObjectPath, InterfaceMap>;

const QString Bluez = QStringLiteral("org.bluez");
const QString Characteristic = QStringLiteral("org.bluez.GattCharacteristic1");
const QString Properties = QStringLiteral("org.freedesktop.DBus.Properties");

// Android TV Voice service characteristics.
const QString VoiceCommandUuid = QStringLiteral("ab5e0002-5a21-4f05-bc7d-af01f617b664");
const QString VoiceAudioUuid = QStringLiteral("ab5e0003-5a21-4f05-bc7d-af01f617b664");
const QString VoiceControlUuid = QStringLiteral("ab5e0004-5a21-4f05-bc7d-af01f617b664");

constexpr quint8 ControlAudioStart = 0x04;
constexpr quint8 ControlAudioStop = 0x00;
constexpr quint8 ControlSync = 0x0A;
constexpr quint8 ControlCapsResponse = 0x0B;

constexpr char CommandMicClose = 0x0D;

// GET_CAPS: protocol 1.0, codecs ADPCM 8 + 16 kHz, interaction model 1 = press-to-talk
// (0 = on request, 3 = hold-to-talk; other values make the remote ignore the button).
// Layout from Google's reference remote firmware (AOSP hardware/telink/atv/refDesignRcu,
// application/audio/gl_audio.c). The Google TV Remote answers `0b 01 00 02 01 00 80 00 00`,
// where the second 01 confirms the model.
constexpr char PressToTalk = 0x01;
const QByteArray GetCaps = QByteArray::fromHex("0a01000003") + PressToTalk;

constexpr int RetryMs = 5000;
constexpr int DecayMs = 50;
// Longer than the voice assistant listens.
constexpr int LimitMs = 35000;
constexpr int SampleRate = 16000;
// Decoded RMS (of a packet) that counts as "loud" for the indicator.
constexpr double LoudRms = 800;

} // namespace

RemoteAssistant::RemoteAssistant(QObject *parent)
    : QObject(parent)
{
    qDBusRegisterMetaType<InterfaceMap>();
    qDBusRegisterMetaType<ObjectMap>();

    // Remotes come and go (sleep, out of range): keep trying until subscribed.
    m_retry.setInterval(RetryMs);
    connect(&m_retry, &QTimer::timeout, this, &RemoteAssistant::subscribe);
    m_retry.start();

    // Let the level fall back when audio stops arriving.
    m_decay.setInterval(DecayMs);
    connect(&m_decay, &QTimer::timeout, this, &RemoteAssistant::decay);

    m_limit.setSingleShot(true);
    m_limit.setInterval(LimitMs);
    connect(&m_limit, &QTimer::timeout, this, &RemoteAssistant::stopListening);

    subscribe();
}

void RemoteAssistant::subscribe()
{
    if (connected() || m_subscribing)
        return;
    m_subscribing = true;
    auto call = QDBusMessage::createMethodCall(Bluez, QStringLiteral("/"), QStringLiteral("org.freedesktop.DBus.ObjectManager"),
                                               QStringLiteral("GetManagedObjects"));
    auto *watcher = new QDBusPendingCallWatcher(QDBusConnection::systemBus().asyncCall(call), this);
    connect(watcher, &QDBusPendingCallWatcher::finished, this, [this](QDBusPendingCallWatcher *finished) {
        const QDBusPendingReply<ObjectMap> reply = *finished;
        finished->deleteLater();
        if (connected() || !reply.isValid()) {
            m_subscribing = false;
            return;
        }
        const ObjectMap objects = reply.value();

        struct VoicePaths
        {
            QString command;
            QString control;
            QString audio;
        };
        QHash<QString, VoicePaths> byDevice;
        for (auto it = objects.cbegin(); it != objects.cend(); ++it) {
            const QVariantMap characteristic = it.value().value(Characteristic);
            if (characteristic.isEmpty())
                continue;
            const QString path = it.key().path();
            // .../dev_XX_XX_XX_XX_XX_XX/serviceNNNN/charNNNN → the device.
            const QString device = path.section(u'/', 0, -3);
            const QString uuid = characteristic.value(QStringLiteral("UUID")).toString();
            if (uuid == VoiceControlUuid)
                byDevice[device].control = path;
            else if (uuid == VoiceAudioUuid)
                byDevice[device].audio = path;
            else if (uuid == VoiceCommandUuid)
                byDevice[device].command = path;
        }
        for (auto it = byDevice.cbegin(); it != byDevice.cend(); ++it) {
            const VoicePaths &paths = it.value();
            if (paths.command.isEmpty() || paths.control.isEmpty() || paths.audio.isEmpty())
                continue;
            const QVariantMap deviceProperties =
                objects.value(QDBusObjectPath(it.key())).value(QStringLiteral("org.bluez.Device1"));
            if (!deviceProperties.value(QStringLiteral("Connected")).toBool())
                continue;
            startNotifications(it.key(), deviceProperties.value(QStringLiteral("Name")).toString(),
                               paths.command, paths.control, paths.audio);
            return;
        }
        m_subscribing = false;
    });
}

void RemoteAssistant::startNotifications(const QString &device, const QString &name, const QString &command,
                                         const QString &control, const QString &audio)
{
    auto startControl = QDBusMessage::createMethodCall(Bluez, control, Characteristic, QStringLiteral("StartNotify"));
    auto *controlWatcher = new QDBusPendingCallWatcher(QDBusConnection::systemBus().asyncCall(startControl), this);
    connect(controlWatcher, &QDBusPendingCallWatcher::finished, this,
            [this, device, name, command, control, audio](QDBusPendingCallWatcher *finished) {
                finished->deleteLater();
                if (finished->isError()) {
                    qCWarning(lcAssistant) << "StartNotify on" << control << "failed:" << finished->error().message();
                    m_subscribing = false;
                    return;
                }
                auto startAudio =
                    QDBusMessage::createMethodCall(Bluez, audio, Characteristic, QStringLiteral("StartNotify"));
                auto *audioWatcher =
                    new QDBusPendingCallWatcher(QDBusConnection::systemBus().asyncCall(startAudio), this);
                connect(audioWatcher, &QDBusPendingCallWatcher::finished, this,
                        [this, device, name, command, control, audio](QDBusPendingCallWatcher *audioFinished) {
                            audioFinished->deleteLater();
                            m_subscribing = false;
                            if (audioFinished->isError()) {
                                qCWarning(lcAssistant)
                                    << "StartNotify on" << audio << "failed:" << audioFinished->error().message();
                                QDBusConnection::systemBus().asyncCall(QDBusMessage::createMethodCall(
                                    Bluez, control, Characteristic, QStringLiteral("StopNotify")));
                                return;
                            }
                            // An empty path in connect() doesn't match all objects: watch each one explicitly.
                            for (const QString &path : {device, control, audio}) {
                                QDBusConnection::systemBus().connect(Bluez, path, Properties,
                                                                     QStringLiteral("PropertiesChanged"), this,
                                                                     SLOT(propertiesChanged(QDBusMessage)));
                            }
                            m_devicePath = device;
                            m_commandPath = command;
                            m_controlPath = control;
                            m_audioPath = audio;
                            qCInfo(lcAssistant) << "listening to the voice service of" << name;

                            send(GetCaps);
                            emit connectedChanged();
                        });
            });
}

void RemoteAssistant::unsubscribe()
{
    if (!connected())
        return;
    qCInfo(lcAssistant) << "remote gone";
    for (const QString &path : {m_devicePath, m_controlPath, m_audioPath}) {
        QDBusConnection::systemBus().disconnect(Bluez, path, Properties, QStringLiteral("PropertiesChanged"), this,
                                                SLOT(propertiesChanged(QDBusMessage)));
    }
    m_devicePath.clear();
    m_commandPath.clear();
    m_controlPath.clear();
    m_audioPath.clear();
    setListening(false);
    emit connectedChanged();
}

void RemoteAssistant::propertiesChanged(const QDBusMessage &message)
{
    const QList<QVariant> args = message.arguments();
    if (args.size() < 2)
        return;
    const QString path = message.path();
    const QVariantMap changed = qdbus_cast<QVariantMap>(args.at(1));

    if (path == m_devicePath && changed.contains(QStringLiteral("Connected"))
        && !changed.value(QStringLiteral("Connected")).toBool()) {
        unsubscribe();
        return;
    }
    if (!changed.contains(QStringLiteral("Value")))
        return;
    const QByteArray value = changed.value(QStringLiteral("Value")).toByteArray();
    if (path == m_controlPath)
        handleControl(value);
    else if (path == m_audioPath)
        handleAudio(value);
}

void RemoteAssistant::send(const QByteArray &command)
{
    auto write = QDBusMessage::createMethodCall(Bluez, m_commandPath, Characteristic, QStringLiteral("WriteValue"));
    write << command << QVariantMap{{QStringLiteral("type"), QStringLiteral("command")}};
    QDBusConnection::systemBus().asyncCall(write);
}

void RemoteAssistant::stopListening()
{
    if (!m_listening)
        return;
    send(QByteArray(1, CommandMicClose) + m_stream);
    setListening(false);
}

void RemoteAssistant::handleControl(const QByteArray &value)
{
    if (value.isEmpty())
        return;
    const auto type = quint8(value.at(0));
    if (type == ControlAudioStart) {
        const bool again = m_listening;
        m_stream = value.size() > 3 ? value.at(3) : 0;
        // Pressed again while listening: that was all.
        if (again)
            stopListening();
        else
            setListening(true);
    } else if (type == ControlAudioStop) {
        setListening(false);
    } else if (type == ControlCapsResponse) {
        const bool pressToTalk = value.size() > 4 && value.at(4) == PressToTalk;
        qCInfo(lcAssistant) << "remote capabilities" << value.toHex(' ')
                            << (pressToTalk ? "(press-to-talk)" : "(NOT press-to-talk)");
    } else if (type != ControlSync) {
        // A sync has the decoder's state, for hosts that lose packets; ours never differed.
        qCInfo(lcAssistant) << "voice control message" << value.toHex(' ');
    }
}

void RemoteAssistant::handleAudio(const QByteArray &value)
{
    if (!m_listening || value.isEmpty())
        return;
    QList<qint16> samples;
    m_decoder.decode(value, samples);
    m_received += samples.size();
    emit audio(QByteArray(reinterpret_cast<const char *>(samples.constData()),
                          samples.size() * qsizetype(sizeof(qint16))));
    // Loudness of this packet.
    double sum = 0;
    for (const qint16 sample : std::as_const(samples))
        sum += double(sample) * sample;
    const double rms = std::sqrt(sum / qMax<qsizetype>(1, samples.size()));
    const qreal target = qBound(0.0, rms / LoudRms, 1.0);
    // Rise fast, fall slowly.
    m_level = target > m_level ? target : m_level * 0.7 + target * 0.3;
    emit levelChanged();
}

void RemoteAssistant::setListening(bool listening)
{
    if (m_listening == listening)
        return;
    m_listening = listening;
    if (listening) {
        qCInfo(lcAssistant) << "Assistant pressed";
        m_decoder.reset();
        m_received = 0;
        m_decay.start();
        m_limit.start();
    } else {
        m_limit.stop();
        qCInfo(lcAssistant) << "microphone closed," << m_received / double(SampleRate) << "s of sound";
    }
    emit listeningChanged();
}

void RemoteAssistant::decay()
{
    if (m_level < 0.01) {
        m_level = 0;
        if (!m_listening)
            m_decay.stop();
    } else {
        m_level *= 0.85;
    }
    emit levelChanged();
}
