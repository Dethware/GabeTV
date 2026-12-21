#include "VoiceSearch.h"

#include <QDBusConnection>
#include <QDBusError>
#include <QLoggingCategory>

Q_LOGGING_CATEGORY(lcVoice, "webapp.voice")

namespace {

constexpr int MessageMs = 4000;
// Longer than the shell keeps the microphone open.
constexpr int ListeningMs = 40000;

} // namespace

VoiceSearch::VoiceSearch(QObject *parent)
    : QObject(parent)
{
    m_hide.setSingleShot(true);
    m_hide.setInterval(MessageMs);
    connect(&m_hide, &QTimer::timeout, this, [this] { showMessage({}); });
    m_limit.setSingleShot(true);
    m_limit.setInterval(ListeningMs);
    connect(&m_limit, &QTimer::timeout, this, [this] { setListening(false); });

    new VoiceSearchAdaptor(this);
    auto bus = QDBusConnection::sessionBus();
    if (!bus.registerObject(QStringLiteral("/local/webapp/voice"), this, QDBusConnection::ExportAdaptors))
        qCWarning(lcVoice) << "can't offer voice search on the session bus:" << bus.lastError().message();
}

void VoiceSearch::setListening(bool listening)
{
    if (listening) {
        showMessage({});
        m_limit.start();
    } else {
        m_limit.stop();
    }
    if (m_listening == listening)
        return;
    m_listening = listening;
    emit listeningChanged();
}

void VoiceSearch::showMessage(const QString &message)
{
    if (message.isEmpty())
        m_hide.stop();
    else
        m_hide.start();
    if (m_message == message)
        return;
    m_message = message;
    emit messageChanged();
}
