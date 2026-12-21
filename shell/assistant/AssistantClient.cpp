#include "AssistantClient.h"

#include <QDBusMessage>
#include <QDBusPendingCallWatcher>
#include <QDBusPendingReply>
#include <QLoggingCategory>

Q_LOGGING_CATEGORY(lcAssistantClient, "tvshell.assistant")

namespace {

const QString Service = QStringLiteral("local.assistant");
const QString Path = QStringLiteral("/local/assistant");

// A web app's voice search (apps/webapp/VoiceSearch.h).
const QString VoicePath = QStringLiteral("/local/webapp/voice");
const QString VoiceInterface = QStringLiteral("local.webapp.Voice");

constexpr int MessageMs = 4000;

// As one would type it: without the full stop or question mark the recognizer ends with.
QString searchTerms(const QString &text)
{
    qsizetype end = text.size();
    while (end > 0 && (text.at(end - 1).isSpace() || QStringLiteral(".,?!…").contains(text.at(end - 1))))
        --end;
    return text.first(end).trimmed();
}

} // namespace

AssistantClient::AssistantClient(QObject *parent)
    : QObject(parent)
{
    m_hide.setSingleShot(true);
    m_hide.setInterval(MessageMs);
    connect(&m_hide, &QTimer::timeout, this, [this] { setMessage({}); });

    QDBusConnection bus = QDBusConnection::sessionBus();
    bus.connect(Service, Path, Service, QStringLiteral("StateChanged"), this, SLOT(onStateChanged(QString)));
    bus.connect(Service, Path, Service, QStringLiteral("Heard"), this, SLOT(onHeard(QString, QString)));
    bus.connect(Service, Path, Service, QStringLiteral("Open"), this, SLOT(onOpen(QString)));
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

void AssistantClient::setSearchService(const QString &service)
{
    if (m_searchService == service)
        return;
    m_searchService = service;
    emit searchServiceChanged();
}

void AssistantClient::setNames(const QStringList &names)
{
    if (m_names == names)
        return;
    m_names = names;
    emit namesChanged();
}

void AssistantClient::press()
{
    m_searchIn = m_searchService;
    if (!m_searchIn.isEmpty())
        tellApp(QStringLiteral("Listening"), true);
    setMessage({});
    m_started = false;

    // Every time: the service may have been restarted. The words help a search too.
    call(QStringLiteral("SetNames"), {m_names});
    // Only this call's answer matters: without the service all of them fail.
    const auto start = QDBusMessage::createMethodCall(
        Service, Path, Service, m_searchIn.isEmpty() ? QStringLiteral("Start") : QStringLiteral("Dictate"));
    auto *watcher = new QDBusPendingCallWatcher(QDBusConnection::sessionBus().asyncCall(start), this);
    connect(watcher, &QDBusPendingCallWatcher::finished, this, [this](QDBusPendingCallWatcher *finished) {
        finished->deleteLater();
        if (!finished->isError()) {
            m_started = true;
            return;
        }
        qCWarning(lcAssistantClient) << "the assistant's service doesn't answer:" << finished->error().message();
        onFailed(tr("The voice assistant isn't running"));
    });
}

void AssistantClient::release()
{
    call(QStringLiteral("Stop"));
    if (!m_searchIn.isEmpty())
        tellApp(QStringLiteral("Listening"), false);
}

void AssistantClient::tellApp(const QString &method, const QVariant &argument)
{
    auto message = QDBusMessage::createMethodCall(m_searchIn, VoicePath, VoiceInterface, method);
    message << argument;
    QDBusConnection::sessionBus().call(message, QDBus::NoBlock);
}

void AssistantClient::call(const QString &method, const QVariantList &arguments)
{
    auto message = QDBusMessage::createMethodCall(Service, Path, Service, method);
    message.setArguments(arguments);
    QDBusConnection::sessionBus().call(message, QDBus::NoBlock);
}

void AssistantClient::onStateChanged(const QString &state)
{
    // It has heard enough.
    if (m_remote && m_started && state != QLatin1String("listening"))
        m_remote->stopListening();
    // What was heard stays up while it is being answered.
    if (state == QLatin1String("idle"))
        m_hide.start();
    else
        m_hide.stop();
}

void AssistantClient::onHeard(const QString &text, const QString &)
{
    const QString nothing = tr("I didn't catch that");
    if (m_searchIn.isEmpty()) {
        setMessage(text.isEmpty() ? nothing : text);
        return;
    }
    const QString terms = searchTerms(text);
    if (terms.isEmpty())
        tellApp(QStringLiteral("Message"), nothing);
    else
        tellApp(QStringLiteral("Search"), terms);
    m_searchIn.clear();
}

void AssistantClient::onOpen(const QString &name)
{
    if (m_names.contains(name))
        emit openRequested(name);
}

void AssistantClient::onFailed(const QString &reason)
{
    if (m_remote)
        m_remote->stopListening();
    if (!m_searchIn.isEmpty()) {
        tellApp(QStringLiteral("Message"), reason);
        m_searchIn.clear();
        return;
    }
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
