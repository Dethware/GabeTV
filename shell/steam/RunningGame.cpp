#include "RunningGame.h"

#include <QDir>
#include <QFile>
#include <QHash>
#include <QLoggingCategory>
#include <QSet>

#include <csignal>
#include <sys/stat.h>
#include <unistd.h>

Q_LOGGING_CATEGORY(lcRunningGame, "tvshell.runninggame")

namespace {

// A game asked to end gets this long before it is made to.
constexpr int EndCheckMs = 500;
constexpr int EndChecks = 10;

QByteArray readProc(int pid, const char *name)
{
    QFile file(QStringLiteral("/proc/%1/%2").arg(pid).arg(QLatin1StringView(name)));
    if (!file.open(QIODevice::ReadOnly))
        return {};
    return file.readAll();
}

} // namespace

RunningGame::RunningGame(QObject *parent)
    : QObject(parent)
{
    m_endTimer.setInterval(EndCheckMs);
    connect(&m_endTimer, &QTimer::timeout, this, [this] {
        const QList<int> left = processes();
        if (!left.isEmpty() && ++m_endChecks < EndChecks)
            return;
        m_endTimer.stop();
        if (!left.isEmpty()) {
            qCWarning(lcRunningGame) << "game" << m_endingAppId << "didn't end: killing" << left;
            signalAll(SIGKILL);
        } else {
            qCInfo(lcRunningGame) << "game" << m_endingAppId << "has ended";
        }
        m_endingAppId = 0;
        m_ending = false;
        emit endingChanged();
        emit ended();
    });
}

// Never leave a game frozen behind: the shell may be restarting.
RunningGame::~RunningGame()
{
    if (m_frozen)
        thaw();
}

void RunningGame::setAppId(quint32 appId)
{
    if (m_appId == appId)
        return;
    m_appId = appId;
    // A game found running (also when the shell started) runs: one the shell froze before
    // it restarted would otherwise stay frozen.
    if (m_appId)
        signalAll(SIGCONT);
    setFrozen(false);
    emit appIdChanged();
}

void RunningGame::freeze()
{
    if (!m_appId || m_frozen || m_ending)
        return;
    qCInfo(lcRunningGame) << "freezing game" << m_appId << ":" << signalAll(SIGSTOP) << "processes";
    setFrozen(true);
}

void RunningGame::thaw()
{
    if (!m_appId)
        return;
    qCInfo(lcRunningGame) << "thawing game" << m_appId << ":" << signalAll(SIGCONT) << "processes";
    setFrozen(false);
}

void RunningGame::end()
{
    if (!m_appId || m_ending)
        return;
    m_endingAppId = m_appId;
    m_endChecks = 0;
    m_ending = true;
    emit endingChanged();
    qCInfo(lcRunningGame) << "ending game" << m_appId << "processes" << processes();
    signalAll(SIGTERM);
    // A stopped process only acts on SIGTERM once it runs again.
    signalAll(SIGCONT);
    setFrozen(false);
    m_endTimer.start();
}

void RunningGame::setFrozen(bool frozen)
{
    if (m_frozen == frozen)
        return;
    m_frozen = frozen;
    emit frozenChanged();
}

int RunningGame::signalAll(int signal) const
{
    const QList<int> found = processes();
    for (int pid : found)
        ::kill(pid, signal);
    return int(found.size());
}

QList<int> RunningGame::processes() const
{
    const quint32 appId = m_ending ? m_endingAppId : m_appId;
    if (!appId)
        return {};
    const QByteArray id = QByteArray::number(appId);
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
        if (!ok || pid == self)
            continue;
        struct stat info;
        if (::stat(QByteArray("/proc/" + entry.toLatin1()).constData(), &info) != 0 || info.st_uid != uid)
            continue;
        // After the name in parentheses (which may itself contain ')'): state, ppid, … (proc(5)).
        const QByteArray rawStat = readProc(pid, "stat");
        const qsizetype close = rawStat.lastIndexOf(')');
        const QList<QByteArray> stat = close >= 0 ? rawStat.mid(close + 1).split(' ') : QList<QByteArray>{};
        parents.insert(pid, stat.value(2).toInt());
        if (readProc(pid, "cmdline").split('\0').contains(launchArg)) {
            matched.insert(pid);
            continue;
        }
        const QList<QByteArray> environment = readProc(pid, "environ").split('\0');
        for (const QByteArray &variable : envEntries) {
            if (environment.contains(variable)) {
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
