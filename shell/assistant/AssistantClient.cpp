#include "AssistantClient.h"

#include <QDBusMessage>
#include <QDBusPendingCallWatcher>
#include <QDBusPendingReply>
#include <QLoggingCategory>

Q_LOGGING_CATEGORY(lcAssistantClient, "tvshell.assistant")

namespace {

const QString Service = QStringLiteral("local.assistant");
const QString Path = QStringLiteral("/local/assistant");

constexpr int MessageMs = 4000;
constexpr int SettleMs = 1000;

} // namespace

AssistantClient::AssistantClient(QObject *parent)
    : QObject(parent)
{
    m_hide.setSingleShot(true);
    m_hide.setInterval(MessageMs);
    connect(&m_hide, &QTimer::timeout, this, [this] { setMessage({}); });
    m_settle.setSingleShot(true);
    m_settle.setInterval(SettleMs);
    connect(&m_settle, &QTimer::timeout, this, [this] { setChangesVolume(false); });

    QDBusConnection bus = QDBusConnection::sessionBus();
    bus.connect(Service, Path, Service, QStringLiteral("StateChanged"), this, SLOT(onStateChanged(QString)));
    bus.connect(Service, Path, Service, QStringLiteral("Heard"), this, SLOT(onHeard(QString, QString)));
    bus.connect(Service, Path, Service, QStringLiteral("Failed"), this, SLOT(onFailed(QString)));
}

void AssistantClient::setRemote(RemoteAssistant *remote)
{
    if (m_remote == remote)
        return;
    if (m_remote)
        m_remote->disconnect(this);
    m_remote = remote;
    if (m_remote) {
        connect(m_remote, &RemoteAssistant::listeningChanged, this,
                [this] { m_remote->listening() ? press() : release(); });
        connect(m_remote, &RemoteAssistant::audio, this,
                [this](const QByteArray &pcm) { call(QStringLiteral("Audio"), {pcm}); });
    }
    emit remoteChanged();
}

void AssistantClient::press()
{
    setMessage({});
    m_settle.stop();
    setChangesVolume(true);

    // Only the first call's answer matters: without the service all of them fail.
    const auto start = QDBusMessage::createMethodCall(Service, Path, Service, QStringLiteral("Start"));
    auto *watcher = new QDBusPendingCallWatcher(QDBusConnection::sessionBus().asyncCall(start), this);
    connect(watcher, &QDBusPendingCallWatcher::finished, this, [this](QDBusPendingCallWatcher *finished) {
        finished->deleteLater();
        if (!finished->isError())
            return;
        qCWarning(lcAssistantClient) << "the assistant's service doesn't answer:" << finished->error().message();
        onFailed(tr("The voice assistant isn't running"));
    });
}

void AssistantClient::release()
{
    call(QStringLiteral("Stop"));
    m_settle.start();
}

void AssistantClient::call(const QString &method, const QVariantList &arguments)
{
    auto message = QDBusMessage::createMethodCall(Service, Path, Service, method);
    message.setArguments(arguments);
    QDBusConnection::sessionBus().call(message, QDBus::NoBlock);
}

void AssistantClient::onStateChanged(const QString &state)
{
    // What was heard stays up while it is being answered.
    if (state == QLatin1String("idle"))
        m_hide.start();
    else
        m_hide.stop();
}

void AssistantClient::onHeard(const QString &text, const QString &)
{
    setMessage(text.isEmpty() ? tr("I didn't catch that") : text);
}

void AssistantClient::onFailed(const QString &reason)
{
    setMessage(reason);
    m_hide.start();
}

void AssistantClient::setMessage(const QString &message)
{
    if (m_message == message)
        return;
    m_message = message;
    emit messageChanged();
}

void AssistantClient::setChangesVolume(bool changes)
{
    if (m_changesVolume == changes)
        return;
    m_changesVolume = changes;
    emit changesVolumeChanged();
}
