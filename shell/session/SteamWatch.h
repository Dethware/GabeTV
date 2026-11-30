#pragma once

#include <QObject>
#include <QSocketNotifier>
#include <QTimer>
#include <QtQml/qqmlregistration.h>

#include <memory>

// Notices when Steam's client is gone, and gets it back.
//
// Steam's start-up unit doesn't restart Steam: when the client crashes under a game, its
// wrapper keeps waiting on the game, the unit stays active and nothing brings Steam back (see
// docs/gabecube-findings.md, "Steam crashed under a running game"). The client writes its
// process ID to ~/.steam/steam.pid; the kernel tells us when that process ends (a pidfd).
// Steam restarting itself (after an update) writes a new ID within moments, so the client
// counts as gone only when no live one has turned up for a while: 10 s after it ended, or a
// minute after the shell started without one (at boot, the file holds the last boot's ID).
class SteamWatch : public QObject
{
    Q_OBJECT
    QML_ELEMENT

    Q_PROPERTY(bool running READ running NOTIFY runningChanged)
    Q_PROPERTY(bool gone READ gone NOTIFY goneChanged)
    Q_PROPERTY(bool busy READ busy NOTIFY busyChanged)

public:
    explicit SteamWatch(QObject *parent = nullptr);
    ~SteamWatch() override;

    // A live client is being watched. Without one, `steam <url>` would start a second Steam,
    // as a child of the shell and outside Gaming Mode.
    bool running() const { return m_pidFd >= 0; }
    bool gone() const { return m_gone; }
    // Ending a game or restarting Steam is under way.
    bool busy() const { return m_busy; }

    // Ends the game with this app ID (every process Steam launched for it), then starts Steam
    // again. Asked to go, then made to, after a few seconds.
    Q_INVOKABLE void endGameAndRestart(quint32 appId);
    // Restarts Steam's unit (steam-launcher.service).
    Q_INVOKABLE void restartSteam();

signals:
    void runningChanged();
    void goneChanged();
    void busyChanged();

private:
    void look();
    void watch(int pid);
    void stopWatching();
    void clientExited();
    void setGone(bool gone);
    void setBusy(bool busy);
    void signalGame(int signal);
    QList<int> gameProcesses() const;
    int readPidFile() const;

    QString m_pidFile;
    int m_pid = 0;
    int m_pidFd = -1;
    std::unique_ptr<QSocketNotifier> m_notifier;
    bool m_gone = false;
    bool m_busy = false;
    quint32 m_endingGame = 0;
    int m_endChecks = 0;
    // Looks for a live client while there is none to watch.
    QTimer m_poll;
    // How long the client may be missing before it counts as gone.
    QTimer m_grace;
    // From asking the game to end to making it.
    QTimer m_endGrace;
};
