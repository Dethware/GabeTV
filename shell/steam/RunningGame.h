#pragma once

#include <QObject>
#include <QTimer>
#include <QtQml/qqmlregistration.h>

// The Steam game that is running, by its app ID (BaseLayer.game): frozen while the shell is
// in front of it, and ended on request.
//
// Steam Input keeps feeding the controllers to the running game whatever is on screen, so a
// game left running behind the shell would play along with every press made in the shell.
// Frozen (SIGSTOP), it gets nothing and makes no sound; it continues where it was when
// thawed (see docs/gabecube-findings.md, "The shell over a running Steam game: input").
//
// Its processes are Steam's launcher for it ("AppId=<id>" in the command line), whatever
// carries the ID in its environment (SteamAppId, SteamGameId: set for the game and inherited
// by its children, Proton's and Wine's included), and everything below those.
class RunningGame : public QObject
{
    Q_OBJECT
    QML_ELEMENT

    Q_PROPERTY(quint32 appId READ appId WRITE setAppId NOTIFY appIdChanged)
    Q_PROPERTY(bool frozen READ frozen NOTIFY frozenChanged)
    Q_PROPERTY(bool ending READ ending NOTIFY endingChanged)

public:
    explicit RunningGame(QObject *parent = nullptr);
    ~RunningGame() override;

    quint32 appId() const { return m_appId; }
    void setAppId(quint32 appId);
    bool frozen() const { return m_frozen; }
    bool ending() const { return m_ending; }

    Q_INVOKABLE void freeze();
    Q_INVOKABLE void thaw();
    // Asks the game's processes to end, then makes them, after a few seconds (ended()).
    Q_INVOKABLE void end();

signals:
    void appIdChanged();
    void frozenChanged();
    void endingChanged();
    void ended();

private:
    QList<int> processes() const;
    int signalAll(int signal) const;
    void setFrozen(bool frozen);

    quint32 m_appId = 0;
    bool m_frozen = false;
    bool m_ending = false;
    quint32 m_endingAppId = 0;
    int m_endChecks = 0;
    QTimer m_endTimer;
};
