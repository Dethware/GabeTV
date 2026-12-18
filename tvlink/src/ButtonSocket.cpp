#include "ButtonSocket.h"

#include "Ssap.h"

#include <QLoggingCategory>
#include <QSslConfiguration>

Q_LOGGING_CATEGORY(lcButtons, "tvlink.buttons")

namespace {
constexpr int PaceMs = 200;
}

ButtonSocket::ButtonSocket(Ssap *ssap, QObject *parent)
    : QObject(parent)
    , m_ssap(ssap)
{
    QSslConfiguration ssl = QSslConfiguration::defaultConfiguration();
    ssl.setPeerVerifyMode(QSslSocket::VerifyNone);
    m_socket.setSslConfiguration(ssl);

    connect(&m_socket, &QWebSocket::connected, this, [this] {
        m_opening = false;
        sendNext();
    });
    connect(&m_socket, &QWebSocket::disconnected, this, [this] {
        m_opening = false;
        if (!m_queued.isEmpty())
            qCWarning(lcButtons) << "button connection ended;" << m_queued.size() << "presses not sent";
        m_queued.clear();
    });
    connect(&m_socket, &QWebSocket::errorOccurred, this, [this](QAbstractSocket::SocketError) {
        qCWarning(lcButtons) << "button connection error:" << m_socket.errorString();
        m_opening = false;
        m_queued.clear();
    });
    // The socket's path belongs to the TV session: a new session needs a new one.
    connect(m_ssap, &Ssap::connectedChanged, this, [this](bool connected) {
        if (!connected) {
            m_opening = false;
            m_queued.clear();
            m_socket.abort();
        }
    });

    m_pace.setSingleShot(true);
    m_pace.setInterval(PaceMs);
    connect(&m_pace, &QTimer::timeout, this, &ButtonSocket::sendNext);
}

void ButtonSocket::press(const QString &name)
{
    m_queued.append(name);
    if (m_socket.state() == QAbstractSocket::ConnectedState) {
        if (!m_pace.isActive())
            sendNext();
    } else if (!m_opening) {
        open();
    }
}

void ButtonSocket::open()
{
    m_opening = true;
    m_ssap->request(QStringLiteral("ssap://com.webos.service.networkinput/getPointerInputSocket"), {},
                    [this](const QJsonObject &payload, const QString &error) {
                        const QString path = payload.value(QStringLiteral("socketPath")).toString();
                        if (!error.isEmpty() || path.isEmpty()) {
                            qCWarning(lcButtons) << "no button connection:" << error;
                            m_opening = false;
                            m_queued.clear();
                            return;
                        }
                        m_socket.open(QUrl(path));
                    });
}

void ButtonSocket::sendNext()
{
    if (m_queued.isEmpty() || m_socket.state() != QAbstractSocket::ConnectedState)
        return;
    m_socket.sendTextMessage(QStringLiteral("type:button\nname:%1\n\n").arg(m_queued.takeFirst()));
    // Also after the last one: a press right after waits its turn.
    m_pace.start();
}
