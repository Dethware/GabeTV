#include "SteamWatch.h"

#include <QDBusConnection>
#include <QDBusMessage>
#include <QDBusPendingCallWatcher>
#include <QDBusPendingReply>
#include <QDir>
#include <QFile>
#include <QHash>
#include <QLoggingCategory>
#include <QSet>

#include <csignal>
#include <sys/stat.h>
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
// A game asked to end gets this long before it is made to.
constexpr int EndCheckMs = 500;
constexpr int EndChecks = 10;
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

    m_endGrace.setInterval(EndCheckMs);
    connect(&m_endGrace, &QTimer::timeout, this, [this] {
        const QList<int> left = gameProcesses();
        if (!left.isEmpty() && ++m_endChecks < EndChecks)
            return;
        m_endGrace.stop();
        if (!left.isEmpty()) {
            qCWarning(lcSteamWatch) << "the game didn't end: killing" << left;
            signalGame(SIGKILL);
        } else {
            qCInfo(lcSteamWatch) << "the game has ended";
        }
        m_endingGame = 0;
        restartSteam();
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
    if (!m_endingGame)
        setBusy(false);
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

void SteamWatch::setBusy(bool busy)
{
    if (m_busy == busy)
        return;
    m_busy = busy;
    emit busyChanged();
}

void SteamWatch::endGameAndRestart(quint32 appId)
{
    if (m_busy)
        return;
    if (!appId) {
        restartSteam();
        return;
    }
    setBusy(true);
    m_endingGame = appId;
    m_endChecks = 0;
    qCInfo(lcSteamWatch) << "ending game" << appId << "processes" << gameProcesses();
    signalGame(SIGTERM);
    m_endGrace.start();
}

void SteamWatch::restartSteam()
{
    setBusy(true);
    qCInfo(lcSteamWatch) << "restarting" << SteamUnit;
    auto call = QDBusMessage::createMethodCall(QStringLiteral("org.freedesktop.systemd1"),
                                               QStringLiteral("/org/freedesktop/systemd1"),
                                               QStringLiteral("org.freedesktop.systemd1.Manager"),
                                               QStringLiteral("RestartUnit"));
    call << SteamUnit << QStringLiteral("replace");
    auto *watcher = new QDBusPendingCallWatcher(QDBusConnection::sessionBus().asyncCall(call), this);
    connect(watcher, &QDBusPendingCallWatcher::finished, this, [this](QDBusPendingCallWatcher *watcher) {
        watcher->deleteLater();
        if (watcher->isError()) {
            qCWarning(lcSteamWatch) << "could not restart" << SteamUnit << watcher->error().message();
            setBusy(false);
        }
        // Otherwise busy until the new client is there (watch()).
    });
}

void SteamWatch::signalGame(int signal)
{
    for (int pid : gameProcesses())
        ::kill(pid, signal);
}

// Every process of ours that Steam launched for the game: Steam's launcher for it (reaper,
// "AppId=<id>" in its command line), whatever carries the game's ID in its environment
// (SteamAppId, SteamGameId: set for the game and inherited by its children, Proton's and
// Wine's included), and everything below those.
QList<int> SteamWatch::gameProcesses() const
{
    if (!m_endingGame)
        return {};
    const QByteArray id = QByteArray::number(m_endingGame);
    const QByteArray launchArg = "AppId=" + id;
    const QList<QByteArray> envEntries = {"SteamAppId=" + id, "SteamGameId=" + id};
    const uid_t uid = ::getuid();
    const int self = int(::getpid());

    QSet<int> matched;
    QHash<int, int> parents;
    const QStringList entries = QDir(QStringLiteral("/proc")).entryList(QDir::Dirs | QDir::NoDotAndDotDot);
    for (const QString &entry : entries) {
        bool ok = false;
        const int pid = entry.toInt(&ok);
        if (!ok || pid == self || pid == m_pid)
            continue;
        struct stat info;
        if (::stat(QByteArray("/proc/" + entry.toLatin1()).constData(), &info) != 0 || info.st_uid != uid)
            continue;
        // After the name in parentheses: state, ppid, … (proc(5)).
        const QList<QByteArray> stat = readProc(pid, "stat").split(')').value(1).split(' ');
        parents.insert(pid, stat.value(2).toInt());
        if (readProc(pid, "cmdline").split('\0').contains(launchArg)) {
            matched.insert(pid);
            continue;
        }
        const QList<QByteArray> environment = readProc(pid, "environ").split('\0');
        for (const QByteArray &entry : envEntries) {
            if (environment.contains(entry)) {
                matched.insert(pid);
                break;
            }
        }
    }

    QList<int> found;
    for (auto it = parents.cbegin(); it != parents.cend(); ++it) {
        for (int pid = it.key(), depth = 0; pid > 1 && depth < 64; pid = parents.value(pid), ++depth) {
            if (matched.contains(pid)) {
                found << it.key();
                break;
            }
        }
    }
    return found;
}

int SteamWatch::readPidFile() const
{
    QFile file(m_pidFile);
    if (!file.open(QIODevice::ReadOnly))
        return 0;
    return file.readAll().trimmed().toInt();
}
