#include "Ssap.h"

#include "Registration.h"

#include <QDir>
#include <QFile>
#include <QFileInfo>
#include <QJsonArray>
#include <QJsonDocument>
#include <QLoggingCategory>
#include <QSslConfiguration>

Q_LOGGING_CATEGORY(lcSsap, "tvlink.ssap")

namespace {

constexpr int PingMs = 10000;
// No pong for this long: the cable was pulled or the TV went away without a word.
constexpr int DeadMs = 25000;
constexpr int QuickRetryMs = 2000;
constexpr int SlowRetryMs = 30000;
// After this many quick retries (about 20 s) the TV is most likely off: try less often.
constexpr int QuickRetries = 10;
const QString RegisterId = QStringLiteral("register");

QString keyPath()
{
    return QDir::homePath() + QStringLiteral("/.config/tvlink/client-key");
}

QString readKey()
{
    QFile file(keyPath());
    if (!file.open(QIODevice::ReadOnly))
        return {};
    return QString::fromUtf8(file.readAll()).trimmed();
}

bool writeKey(const QString &key)
{
    QDir().mkpath(QFileInfo(keyPath()).path());
    QFile file(keyPath());
    // Readable by this user alone: anyone with the key controls the TV.
    if (!file.open(QIODevice::WriteOnly | QIODevice::Truncate, QFileDevice::ReadOwner | QFileDevice::WriteOwner))
        return false;
    file.setPermissions(QFileDevice::ReadOwner | QFileDevice::WriteOwner);
    return file.write(key.toUtf8()) == key.toUtf8().size();
}

} // namespace

Ssap::Ssap(QObject *parent)
    : QObject(parent)
{
    // The TV's certificate is its own and self-signed; what makes the TV the TV is the
    // cable it sits on (tv-link.network).
    QSslConfiguration ssl = QSslConfiguration::defaultConfiguration();
    ssl.setPeerVerifyMode(QSslSocket::VerifyNone);
    m_socket.setSslConfiguration(ssl);

    connect(&m_socket, &QWebSocket::connected, this, &Ssap::registerClient);
    connect(&m_socket, &QWebSocket::disconnected, this, &Ssap::onClosed);
    connect(&m_socket, &QWebSocket::textMessageReceived, this, &Ssap::onMessage);
    connect(&m_socket, &QWebSocket::pong, this, [this] { m_sincePong.restart(); });
    // A connection that never came up ends here, not always in disconnected.
    connect(&m_socket, &QWebSocket::errorOccurred, this, [this] {
        if (m_socket.state() == QAbstractSocket::UnconnectedState)
            onClosed();
    });

    m_retry.setSingleShot(true);
    connect(&m_retry, &QTimer::timeout, this, &Ssap::open);
    m_ping.setInterval(PingMs);
    connect(&m_ping, &QTimer::timeout, this, [this] {
        if (m_sincePong.elapsed() > DeadMs) {
            qCInfo(lcSsap) << "the TV stopped answering";
            m_socket.abort();
            return;
        }
        m_socket.ping();
    });

    open();
}

QString Ssap::address()
{
    return qEnvironmentVariable("TVLINK_ADDRESS", QStringLiteral("192.168.77.2"));
}

void Ssap::open()
{
    m_socket.open(QUrl(QStringLiteral("wss://%1:3001").arg(address())));
}

void Ssap::scheduleRetry()
{
    if (m_retry.isActive())
        return;
    m_retry.start(m_failures < QuickRetries ? QuickRetryMs : SlowRetryMs);
    ++m_failures;
}

void Ssap::registerClient()
{
    m_failures = 0;
    m_sincePong.restart();
    m_ping.start();
    const QString key = readKey();
    if (key.isEmpty() && !m_pairing) {
        qCWarning(lcSsap) << "connected, but not paired with the TV: run \"tvlink pair\"";
        return;
    }
    QJsonObject payload{
        {QStringLiteral("forcePairing"), false},
        {QStringLiteral("pairingType"), QStringLiteral("PROMPT")},
        {QStringLiteral("manifest"), registrationManifest()},
    };
    // A pairing asks without a key, so that the TV puts its prompt up.
    if (!m_pairing)
        payload.insert(QStringLiteral("client-key"), key);
    send({{QStringLiteral("type"), QStringLiteral("register")},
          {QStringLiteral("id"), RegisterId},
          {QStringLiteral("payload"), payload}});
}

void Ssap::pair(Reply done)
{
    if (m_pairing) {
        done({}, QStringLiteral("a pairing is already waiting for the TV"));
        return;
    }
    m_pairing = std::move(done);
    if (m_socket.state() == QAbstractSocket::ConnectedState)
        registerClient();
    // Otherwise it registers this way as soon as the TV is there.
}

void Ssap::send(const QJsonObject &message)
{
    m_socket.sendTextMessage(QString::fromUtf8(QJsonDocument(message).toJson(QJsonDocument::Compact)));
}

void Ssap::request(const QString &uri, const QJsonObject &payload, Reply reply)
{
    if (!m_registered) {
        reply({}, QStringLiteral("not connected to the TV"));
        return;
    }
    const QString id = QStringLiteral("r%1").arg(m_nextId++);
    m_pending.insert(id, std::move(reply));
    send({{QStringLiteral("type"), QStringLiteral("request")},
          {QStringLiteral("id"), id},
          {QStringLiteral("uri"), uri},
          {QStringLiteral("payload"), payload}});
}

void Ssap::subscribe(const QString &uri, const QJsonObject &payload, Reply update)
{
    const QString id = QStringLiteral("s%1").arg(m_nextId++);
    m_subscriptions.insert(id, {uri, payload, std::move(update)});
    if (m_registered)
        send({{QStringLiteral("type"), QStringLiteral("subscribe")},
              {QStringLiteral("id"), id},
              {QStringLiteral("uri"), uri},
              {QStringLiteral("payload"), payload}});
}

void Ssap::luna(const QString &uri, const QJsonObject &params, Reply done)
{
    const QJsonObject alert{
        {QStringLiteral("message"), QStringLiteral(" ")},
        {QStringLiteral("buttons"), QJsonArray{QJsonObject{{QStringLiteral("label"), QString()}}}},
        {QStringLiteral("onclose"),
         QJsonObject{{QStringLiteral("uri"), QStringLiteral("luna://") + uri}, {QStringLiteral("params"), params}}},
    };
    request(QStringLiteral("ssap://system.notifications/createAlert"), alert,
            [this, done = std::move(done)](const QJsonObject &payload, const QString &error) {
                if (!error.isEmpty()) {
                    done({}, error);
                    return;
                }
                const QString alertId = payload.value(QStringLiteral("alertId")).toString();
                request(QStringLiteral("ssap://system.notifications/closeAlert"),
                        {{QStringLiteral("alertId"), alertId}}, done);
            });
}

void Ssap::onMessage(const QString &text)
{
    const QJsonObject message = QJsonDocument::fromJson(text.toUtf8()).object();
    const QString type = message.value(QStringLiteral("type")).toString();
    const QString id = message.value(QStringLiteral("id")).toString();
    const QJsonObject payload = message.value(QStringLiteral("payload")).toObject();
    QString error;
    if (type == QLatin1String("error"))
        error = message.value(QStringLiteral("error")).toString();
    else if (payload.value(QStringLiteral("returnValue")) == false)
        error = payload.value(QStringLiteral("errorText")).toString(QStringLiteral("failed"));

    if (id == RegisterId) {
        if (type == QLatin1String("registered")) {
            const QString key = payload.value(QStringLiteral("client-key")).toString();
            if (!key.isEmpty() && key != readKey() && !writeKey(key))
                qCWarning(lcSsap) << "couldn't keep the TV's key in" << keyPath();
            m_registered = true;
            qCInfo(lcSsap) << "connected to the TV at" << address();
            emit connectedChanged(true);
            for (auto it = m_subscriptions.cbegin(); it != m_subscriptions.cend(); ++it)
                send({{QStringLiteral("type"), QStringLiteral("subscribe")},
                      {QStringLiteral("id"), it.key()},
                      {QStringLiteral("uri"), it->uri},
                      {QStringLiteral("payload"), it->payload}});
            if (m_pairing)
                std::exchange(m_pairing, nullptr)({}, {});
        } else if (!error.isEmpty()) {
            // A key the TV no longer knows (a reset TV) ends here too.
            qCWarning(lcSsap) << "the TV refused to register:" << error;
            if (m_pairing)
                std::exchange(m_pairing, nullptr)({}, error);
        } else {
            qCInfo(lcSsap) << "the TV shows its pairing prompt";
        }
        return;
    }

    const auto subscription = m_subscriptions.constFind(id);
    if (subscription != m_subscriptions.cend()) {
        subscription->update(payload, error);
        return;
    }
    if (Reply reply = m_pending.take(id))
        reply(payload, error);
}

void Ssap::onClosed()
{
    m_ping.stop();
    const bool wasRegistered = std::exchange(m_registered, false);
    failPending(QStringLiteral("the connection to the TV ended"));
    if (wasRegistered) {
        qCInfo(lcSsap) << "lost the TV:" << m_socket.errorString();
        emit connectedChanged(false);
    } else if (m_failures == 0) {
        qCInfo(lcSsap) << "can't reach the TV at" << address() << "-" << m_socket.errorString();
    }
    scheduleRetry();
}

void Ssap::failPending(const QString &error)
{
    const auto pending = std::exchange(m_pending, {});
    for (const Reply &reply : pending)
        reply({}, error);
}
