#include "Player.h"

#include <QLoggingCategory>
#include <QProcess>

Q_LOGGING_CATEGORY(lcPlayer, "assistant.player")

namespace {

// pw-cat ends when its input does, which can cut off what is still in its buffer.
constexpr int TailMs = 200;

} // namespace

Player::~Player()
{
    stop();
}

void Player::play(const Speech &speech)
{
    stop();
    m_process = new QProcess(this);
    m_process->setProcessChannelMode(QProcess::ForwardedErrorChannel);
    connect(m_process, &QProcess::finished, this, [this](int code) {
        if (code != 0)
            qCWarning(lcPlayer) << "pw-cat ended with" << code;
        m_process->deleteLater();
        m_process = nullptr;
        emit finished();
    });
    connect(m_process, &QProcess::errorOccurred, this, [this, process = m_process](QProcess::ProcessError error) {
        // Anything else is followed by finished(). Queued, so another may be playing by now.
        if (error != QProcess::FailedToStart || process != m_process)
            return;
        qCWarning(lcPlayer) << "can't start pw-cat";
        m_process->deleteLater();
        m_process = nullptr;
        emit finished();
    }, Qt::QueuedConnection);
    m_process->start(QStringLiteral("pw-cat"),
                     {QStringLiteral("--playback"), QStringLiteral("--raw"), QStringLiteral("--format"),
                      QStringLiteral("s16"), QStringLiteral("--rate"), QString::number(speech.sampleRate),
                      QStringLiteral("--channels"), QStringLiteral("1"), QStringLiteral("--properties"),
                      QStringLiteral("node.name=assistant-voice node.description=\"Voice assistant\""),
                      QStringLiteral("-")});
    m_process->write(reinterpret_cast<const char *>(speech.samples.constData()),
                     speech.samples.size() * qsizetype(sizeof(qint16)));
    m_process->write(QByteArray(speech.sampleRate * TailMs / 1000 * qsizetype(sizeof(qint16)), '\0'));
    m_process->closeWriteChannel();
}

void Player::stop()
{
    if (!m_process)
        return;
    m_process->disconnect(this);
    m_process->kill();
    m_process->waitForFinished(500);
    m_process->deleteLater();
    m_process = nullptr;
}
