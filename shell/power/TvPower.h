#pragma once

#include <QElapsedTimer>
#include <QObject>
#include <QTimer>
#include <QtQml/qqmlregistration.h>

// The TV's power, over HDMI-CEC through SteamOS's cecd (user session D-Bus): the TV is just a
// screen, so it goes to standby when the shell's screen sleeps and comes on when it wakes.
// The soundbar on the TV's ARC follows the TV.
//
// A wake is checked: the TV is asked for its power status until it reports on, and woken
// again while it stays in standby. Coming on, the TV drops the HDMI connection and its CEC
// address for about 10 s and answers nothing; that counts as on its way. After a resume the
// wake waits for the link first (the HDMI output connected, cecd with its CEC address): one
// sent a second after a resume, while the output was still being set up, went unheeded (see
// docs/gabecube-findings.md, "The TV stayed off after a resume").
//
// Steam's HDMI CEC settings must not let the TV act on the machine: with "Sleep when turning
// off the TV" on, the TV's answer to our standby puts the machine to sleep. And "Turn on TV
// when resuming from sleep" should be off, since the shell keeps the screen off after a wake
// by the remote (IdleController's ready state). cecd's "Turn off TV when going to sleep" may
// stay on: after a sleep that left the screen on (one Steam started), the TV is woken again
// here.
class TvPower : public QObject
{
    Q_OBJECT
    QML_ELEMENT

    // false: the TV is told to go to standby; true: to come on and show this machine.
    Q_PROPERTY(bool on READ on WRITE setOn NOTIFY onChanged)

public:
    explicit TvPower(QObject *parent = nullptr);

    bool on() const { return m_on; }
    void setOn(bool on);

signals:
    void onChanged();

private slots:
    // logind: true before a sleep, false after the resume.
    void prepareForSleep(bool start);

private:
    // Turns the TV on: once the link is there, then checked until it reports on.
    void startWake(const char *why);
    void stopWake();
    void sendWake();
    void checkLink();
    void checkPower();
    bool hdmiConnected() const;
    void call(const QString &method, const QVariantList &arguments);

    bool m_on = true;
    int m_wakes = 0;
    int m_standbyAnswers = 0;
    bool m_checkingLink = false;
    bool m_asking = false;
    QElapsedTimer m_sinceResume;
    QElapsedTimer m_sinceWaitStart;
    QElapsedTimer m_sinceWake;
    QElapsedTimer m_sinceFirstWake;
    // While waiting for the link before a wake.
    QTimer m_linkTimer;
    // While checking that the TV came on.
    QTimer m_checkTimer;
};
