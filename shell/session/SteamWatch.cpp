#include "SteamWatch.h"

#include <QDBusConnection>
#include <QDBusMessage>
#include <QDBusPendingCallWatcher>
#include <QDBusPendingReply>
#include <QDir>
#include <QFile>
#include <QLoggingCategory>

#include <sys/syscall.h>
#include <unistd.h>

Q_LOGGING_CATEGORY(lcSteamWatch, "tvshell.steamwatch")

namespace {

constexpr int PollIntervalMs = 1000;
// Steam restarting itself after an update has a new client within a few seconds.
constexpr int GoneAfterMs = 10000;
// Started with no client running: at boot Steam's is there within seconds; after the shell
// restarted while Steam was gone, there won't be one.
constexpr int GoneAtStartAfterMs = 60000;
const QString SteamUnit = QStringLiteral("steam-launcher.service");

QByteArray readProc(int pid, const char *name)
{
    QFile file(QStringLiteral("/proc/%1/%2").arg(pid).arg(QLatin1StringView(name)));
    if (!file.open(QIODevice::ReadOnly))
        return {};
    return file.readAll();
}

} // namespace

SteamWatch::SteamWatch(QObject *parent)
    : QObject(parent)
    , m_pidFile(QDir::homePath() + QStringLiteral("/.steam/steam.pid"))
{
    m_poll.setInterval(PollIntervalMs);
    connect(&m_poll, &QTimer::timeout, this, &SteamWatch::look);

    m_grace.setSingleShot(true);
    connect(&m_grace, &QTimer::timeout, this, [this] {
        qCWarning(lcSteamWatch) << "Steam's client has been gone for" << m_grace.interval() / 1000 << "s";
        setGone(true);
    });

    look();
    if (m_pidFd < 0) {
        qCInfo(lcSteamWatch) << "no Steam client running yet";
        m_poll.start();
        m_grace.start(GoneAtStartAfterMs);
    }
}

SteamWatch::~SteamWatch()
{
    stopWatching();
}

void SteamWatch::look()
{
    const int pid = readPidFile();
    if (pid <= 0 || readProc(pid, "comm").trimmed() != "steam")
        return;
    watch(pid);
}

void SteamWatch::watch(int pid)
{
    const int fd = int(::syscall(SYS_pidfd_open, pid, 0));
    if (fd < 0)
        return; // gone in the meantime
    stopWatching();
    m_pid = pid;
    m_pidFd = fd;
    m_notifier = std::make_unique<QSocketNotifier>(fd, QSocketNotifier::Read);
    connect(m_notifier.get(), &QSocketNotifier::activated, this, &SteamWatch::clientExited);
    m_poll.stop();
    m_grace.stop();
    qCInfo(lcSteamWatch) << "watching Steam's client, process" << pid;
    emit runningChanged();
    setGone(false);
}

void SteamWatch::stopWatching()
{
    m_notifier.reset();
    if (m_pidFd >= 0)
        ::close(m_pidFd);
    m_pidFd = -1;
    m_pid = 0;
}

void SteamWatch::clientExited()
{
    qCWarning(lcSteamWatch) << "Steam's client (process" << m_pid << ") has exited";
    stopWatching();
    emit runningChanged();
    m_poll.start();
    if (!m_grace.isActive())
        m_grace.start(GoneAfterMs);
}

void SteamWatch::setGone(bool gone)
{
    if (m_gone == gone)
        return;
    m_gone = gone;
    emit goneChanged();
}

void SteamWatch::restartSteam()
{
    qCInfo(lcSteamWatch) << "restarting" << SteamUnit;
    auto call = QDBusMessage::createMethodCall(QStringLiteral("org.freedesktop.systemd1"),
                                               QStringLiteral("/org/freedesktop/systemd1"),
                                               QStringLiteral("org.freedesktop.systemd1.Manager"),
                                               QStringLiteral("RestartUnit"));
    call << SteamUnit << QStringLiteral("replace");
    auto *watcher = new QDBusPendingCallWatcher(QDBusConnection::sessionBus().asyncCall(call), this);
    connect(watcher, &QDBusPendingCallWatcher::finished, this, [](QDBusPendingCallWatcher *watcher) {
        watcher->deleteLater();
        if (watcher->isError())
            qCWarning(lcSteamWatch) << "could not restart" << SteamUnit << watcher->error().message();
    });
}

int SteamWatch::readPidFile() const
{
    QFile file(m_pidFile);
    if (!file.open(QIODevice::ReadOnly))
        return 0;
    return file.readAll().trimmed().toInt();
}
