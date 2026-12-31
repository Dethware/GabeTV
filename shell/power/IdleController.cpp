#include "IdleController.h"

#include <QCoreApplication>
#include <QDateTime>
#include <QDBusConnection>
#include <QDBusMessage>
#include <QDBusPendingCallWatcher>
#include <QDBusPendingReply>
#include <QKeyEvent>
#include <QLoggingCategory>
#include <QProcess>
#include <QSettings>
#include <QStandardPaths>

Q_LOGGING_CATEGORY(lcIdle, "tvshell.idle")

namespace {

QString configPath()
{
    return QStandardPaths::writableLocation(QStandardPaths::ConfigLocation) + QStringLiteral("/tvshell/tvshell.conf");
}

constexpr int TickMs = 1000;
// Key presses this soon after waking up only woke us; don't let them act.
constexpr int SwallowAfterWakeMs = 400;
// The Power press that turned the screen off also shows up as input (gamescope's input
// counter, its key release): don't let that wake the screen right away.
constexpr int IgnoreAfterScreenOffMs = 1000;
// Gamescope's input counter moves by itself as the machine resumes. Its notice can arrive
// after logind's word that we're back (1 ms after it once, 2026-11-29), and then woke the
// screen the remote had only been picked up for.
constexpr int IgnoreAfterResumeMs = 1000;
// Handing the screen between the shell and an app, gamescope shows neither for a moment:
// counting only stops (and the screensaver gives way to Steam) once that lasts.
constexpr int CountingLostMs = 1500;
// A short Power press completes (on release) this soon after its press woke the screen.
constexpr int JustWokeMs = 1500;
// Music that pauses for less than this hasn't stopped (the gap between two tracks).
constexpr int AudioStoppedMs = 20000;
// "Screen on" is sent again this often, this many times, after waking.
constexpr int ScreenWakeRepeatMs = 2000;
constexpr int ScreenWakeRepeats = 3;
// After a resume the remote didn't hold, the remote connecting within this long makes it the
// remote's wake. It connected 64 to 148 ms after the resumes it caused (log, 2026-11-25).
constexpr int ReadyWindowMs = 2000;
// The remote's connection can drop and come back at once as it connects: 95 ms apart, right
// after a wake (log, 2026-12-07). Sleeping on such a drop leaves the remote connected at sleep,
// and then it can't wake us. So it has let go only once it has stayed away this long.
constexpr int LetGoGraceMs = 2000;
// Wait this long after turning the screen/TV off before calling logind.Suspend(): sending CEC
// Standby and entering s2idle in the same instant catches cros-ec-cec mid-transaction, which
// fires ACPI EC GPE 0x0A 0.05–0.34 s into sleep and wakes the machine right back up.
constexpr int ScreenOffBeforeSuspendMs = 6000;
// Brief pause after resume so journald finishes draining ath11k's kernel wake-reason line
// before journalctl reads it, and a safety cap so a normal wake never stalls.
constexpr int WakeReasonDelayMs = 150;
constexpr int WakeReasonTimeoutMs = 1500;
// After a spurious QCA2066 WOW_REASON_PAGE_FAULT wake (SteamOS#3247) or an immediate ACPI
// EC GPE suspend bounce, wait long enough for Wi-Fi to finish reconnecting before re-sleeping;
// sleeping within ~2 s can crash the firmware (MHI_CB_EE_RDDM).
constexpr int SpuriousWakeResleepMs = 30000;
// A resume within this long (wall-clock) with "ACPI EC GPE status set" is an aborted suspend
// (observed at 0–0.34 s in s2idle, ~2–3 s wall-clock). Reset the retry counter after a sleep
// that lasted at least EcBounceResetMs.
constexpr qint64 EcBounceMaxMs = 5000;
constexpr qint64 EcBounceResetMs = 10000;
constexpr int MaxEcBounceRetries = 3;
// After waking from ScreenOff via automation (e.g. an incoming call), return to sleep this
// long after foreground activity ends if no local user input arrived.
constexpr int AutomationIdleSleepS = 120;

} // namespace

IdleController::IdleController(QObject *parent)
    : QObject(parent)
{
    QSettings settings(configPath(), QSettings::IniFormat);
    settings.beginGroup(QStringLiteral("idle"));
    m_screensaverAfter = settings.value(QStringLiteral("screensaverAfter"), m_screensaverAfter).toInt();
    m_screenOffAfter = settings.value(QStringLiteral("screenOffAfter"), m_screenOffAfter).toInt();
    m_suspendAfter = settings.value(QStringLiteral("suspendAfter"), m_suspendAfter).toInt();
    qCInfo(lcIdle) << "screensaver after" << m_screensaverAfter << "s, screen off after" << m_screenOffAfter
                   << "s, suspend after" << m_suspendAfter << "s (0 = never)";

    m_audioStopped.setSingleShot(true);
    m_audioStopped.setInterval(AudioStoppedMs);
    connect(&m_audioStopped, &QTimer::timeout, this, [this] { applyAudioPlaying(false); });

    m_screenWake.setInterval(ScreenWakeRepeatMs);
    connect(&m_screenWake, &QTimer::timeout, this, [this] {
        if (m_screenSleeping || m_screenWakeRepeats-- <= 0) {
            m_screenWake.stop();
            return;
        }
        sendScreenSleeping();
    });

    // A shell (re)started while gamescope had the screen asleep (a deploy during screen off)
    // would otherwise leave it dark: it starts awake, so it says so once.
    QTimer::singleShot(0, this, [this] {
        if (m_screenSleeping)
            return;
        sendScreenSleeping();
        repeatScreenWake();
    });

    m_countingLost.setSingleShot(true);
    m_countingLost.setInterval(CountingLostMs);
    connect(&m_countingLost, &QTimer::timeout, this, [this] { applyCounting(false); });

    m_readyWindow.setSingleShot(true);
    m_readyWindow.setInterval(ReadyWindowMs);
    connect(&m_readyWindow, &QTimer::timeout, this, &IdleController::readyWindowEnded);

    m_letGoGrace.setSingleShot(true);
    m_letGoGrace.setInterval(LetGoGraceMs);
    connect(&m_letGoGrace, &QTimer::timeout, this, &IdleController::sleepIfDue);

    m_wakeCheckDelay.setSingleShot(true);
    m_wakeCheckDelay.setInterval(WakeReasonDelayMs);
    connect(&m_wakeCheckDelay, &QTimer::timeout, this, &IdleController::checkWakeReason);

    m_wakeCheckTimeout.setSingleShot(true);
    m_wakeCheckTimeout.setInterval(WakeReasonTimeoutMs);
    connect(&m_wakeCheckTimeout, &QTimer::timeout, this, [this] {
        qCWarning(lcIdle) << "wake-reason check timed out: waking as usual";
        cancelWakeCheck();
        finishResume({});
    });

    m_sinceActivity.start();
    m_tick.setInterval(TickMs);
    connect(&m_tick, &QTimer::timeout, this, &IdleController::tick);
    m_tick.start();

    QCoreApplication::instance()->installEventFilter(this);
    takeSuspendKey();
    // The press that wakes the machine usually goes to Steam, not to us.
    QDBusConnection::systemBus().connect(QStringLiteral("org.freedesktop.login1"),
                                         QStringLiteral("/org/freedesktop/login1"),
                                         QStringLiteral("org.freedesktop.login1.Manager"),
                                         QStringLiteral("PrepareForSleep"), this, SLOT(prepareForSleep(bool)));
}

void IdleController::prepareForSleep(bool start)
{
    if (start) {
        cancelWakeCheck();
        m_spuriousWakeWait.invalidate();
        m_resleepReason.clear();
        m_automationWake = false;
        m_sleepStartMs = QDateTime::currentMSecsSinceEpoch();
        m_remoteHeldSleep = m_remoteConnected;
        emit aboutToSleep();
        return;
    }
    m_suspended = false;
    m_waitingForRemote = false;
    m_sinceResume.start();
    cancelWakeCheck();
    m_wakeCheckDelay.start();
}

void IdleController::checkWakeReason()
{
    if (m_wakeCheck)
        return;
    auto *process = new QProcess(this);
    m_wakeCheck = process;
    m_wakeCheckTimeout.start();
    connect(process, &QProcess::finished, this, [this, process](int exitCode, QProcess::ExitStatus exitStatus) {
        if (m_wakeCheck != process)
            return;
        m_wakeCheck = nullptr;
        m_wakeCheckTimeout.stop();
        const QString output = (exitStatus == QProcess::NormalExit && exitCode == 0)
            ? QString::fromUtf8(process->readAllStandardOutput())
            : QString();
        process->deleteLater();
        finishWakeCheck(output);
    });
    connect(process, &QProcess::errorOccurred, this, [this, process](QProcess::ProcessError error) {
        if (m_wakeCheck != process)
            return;
        qCWarning(lcIdle) << "journalctl wake-reason check failed:" << error;
        m_wakeCheck = nullptr;
        m_wakeCheckTimeout.stop();
        process->deleteLater();
        finishResume({});
    });
    process->start(QStringLiteral("journalctl"),
                   {QStringLiteral("-b"), QStringLiteral("-k"), QStringLiteral("-r"),
                    QStringLiteral("-g"),
                    QStringLiteral("PM: suspend entry|ACPI: EC: ACPI EC GPE status set|wow wakeup host reason|wow_pg_fault"),
                    QStringLiteral("-n"), QStringLiteral("12"),
                    QStringLiteral("--no-pager"), QStringLiteral("--output=cat")});
}

void IdleController::cancelWakeCheck()
{
    m_wakeCheckDelay.stop();
    m_wakeCheckTimeout.stop();
    if (!m_wakeCheck)
        return;
    QProcess *process = m_wakeCheck;
    m_wakeCheck = nullptr;
    process->disconnect(this);
    if (process->state() != QProcess::NotRunning)
        process->kill();
    process->deleteLater();
}

void IdleController::finishWakeCheck(const QString &output)
{
    const qint64 sleptMs = m_sleepStartMs > 0 ? (QDateTime::currentMSecsSinceEpoch() - m_sleepStartMs) : -1;
    if (sleptMs >= EcBounceResetMs)
        m_ecBounceCount = 0;

    bool pageFault = false;
    bool ecGpe = false;
    QString wowReason;
    QString faultData;
    for (const QString &line : output.split(QLatin1Char('\n'), Qt::SkipEmptyParts)) {
        if (line.contains(QLatin1String("PM: suspend entry")))
            break;
        if (line.contains(QLatin1String("ACPI: EC: ACPI EC GPE status set")))
            ecGpe = true;
        if (line.contains(QLatin1String("WOW_REASON_PAGE_FAULT"))) {
            pageFault = true;
            wowReason = QStringLiteral("WOW_REASON_PAGE_FAULT");
        } else if (wowReason.isEmpty()) {
            const int idx = line.indexOf(QLatin1String("WOW_REASON_"));
            if (idx >= 0)
                wowReason = line.mid(idx).trimmed();
        }
        const int faultIdx = line.indexOf(QLatin1String("wow_pg_fault "));
        if (faultIdx >= 0 && faultData.isEmpty())
            faultData = line.mid(faultIdx + 13).simplified();
    }
    if (pageFault) {
        enterSpuriousWake(faultData);
        return;
    }
    if (wowReason == QLatin1String("WOW_REASON_RECV_MAGIC_PATTERN")) {
        enterHeadlessWake();
        return;
    }
    if (ecGpe && m_state == State::ScreenOff && sleptMs >= 0 && sleptMs < EcBounceMaxMs) {
        enterEcBounce(sleptMs);
        return;
    }
    finishResume(wowReason);
}

void IdleController::enterSpuriousWake(const QString &faultData)
{
    qCInfo(lcIdle).noquote()
        << QStringLiteral("spurious Wi-Fi wake (WOW_REASON_PAGE_FAULT%1): keeping screen off, sleeping again in %2 s")
               .arg(faultData.isEmpty() ? QString() : QStringLiteral(", ") + faultData)
               .arg(SpuriousWakeResleepMs / 1000);
    if (m_state != State::ScreenOff)
        setState(State::ScreenOff);
    else
        sendScreenSleeping();
    m_sleepAsked = true;
    m_resleepReason = QStringLiteral("spurious Wi-Fi wake");
    m_spuriousWakeWait.start();
}

void IdleController::enterEcBounce(qint64 sleptMs)
{
    if (m_ecBounceCount >= MaxEcBounceRetries) {
        qCWarning(lcIdle).noquote()
            << QStringLiteral("suspend bounced %1 times in a row (ACPI EC GPE after %2 ms): staying awake with the screen off")
                   .arg(m_ecBounceCount)
                   .arg(sleptMs);
        m_sleepAsked = false;
        m_resleepReason.clear();
        m_spuriousWakeWait.invalidate();
        m_sinceActivity.restart();
        m_sinceWatched.invalidate();
        sendScreenSleeping();
        return;
    }
    ++m_ecBounceCount;
    qCInfo(lcIdle).noquote()
        << QStringLiteral("suspend bounced immediately (ACPI EC GPE after %1 ms, retry %2/%3): keeping screen off, sleeping again in %4 s")
               .arg(sleptMs)
               .arg(m_ecBounceCount)
               .arg(MaxEcBounceRetries)
               .arg(SpuriousWakeResleepMs / 1000);
    sendScreenSleeping();
    m_sleepAsked = true;
    m_resleepReason = QStringLiteral("EC GPE bounce");
    m_spuriousWakeWait.start();
}

void IdleController::enterHeadlessWake()
{
    qCInfo(lcIdle) << "resumed (Wi-Fi magic packet): keeping screen off until input or idle suspend";
    m_sleepAsked = false;
    m_automationWake = false;
    m_resleepReason.clear();
    m_spuriousWakeWait.invalidate();
    m_ecBounceCount = 0;
    m_sinceActivity.restart();
    m_sinceWatched.invalidate();
    if (m_state != State::ScreenOff)
        setState(State::ScreenOff);
    else
        sendScreenSleeping();
}

void IdleController::finishResume(const QString &wowReason)
{
    Q_UNUSED(wowReason);
    // Only a remote that must let go can have woken us without a press.
    if (m_remoteMustLetGo && !m_remoteHeldSleep) {
        // The remote may have woken us. It may even have connected before this signal came.
        if (m_state != State::ScreenOff)
            setState(State::ScreenOff);
        else
            sendScreenSleeping();
        if (m_remoteConnected) {
            enterReady();
        } else {
            qCInfo(lcIdle) << "resumed; waiting" << ReadyWindowMs << "ms to see whether the remote woke us";
            m_readyWindow.start();
        }
        return;
    }
    if (m_remoteMustLetGo)
        qCInfo(lcIdle) << "resumed (the remote held on at sleep, so something else woke us)";
    else
        qCInfo(lcIdle) << "resumed";
    wake();
    // Also when we were awake already (a sleep started by Steam): the screen has to come
    // back either way.
    if (!m_screenSleeping) {
        sendScreenSleeping();
        repeatScreenWake();
    }
}

void IdleController::enterReady()
{
    m_readyWindow.stop();
    qCInfo(lcIdle) << "the remote woke us (picked up or moved): screen stays off until a key,"
                   << "asleep again once the remote lets go";
    m_sleepAsked = true;
}

void IdleController::readyWindowEnded()
{
    qCInfo(lcIdle) << "the remote didn't connect: something else woke us";
    wake();
}

void IdleController::setRemoteConnected(bool connected)
{
    if (m_remoteConnected == connected)
        return;
    m_remoteConnected = connected;
    emit remoteConnectedChanged();
    if (connected) {
        m_letGoGrace.stop();
        if (m_readyWindow.isActive())
            enterReady();
    } else {
        m_letGoGrace.start();
    }
}

void IdleController::setRemoteMustLetGo(bool mustLetGo)
{
    if (m_remoteMustLetGo == mustLetGo)
        return;
    m_remoteMustLetGo = mustLetGo;
    qCInfo(lcIdle) << (mustLetGo ? "sleep waits for the remote to let go" : "sleep doesn't wait for the remote");
    emit remoteMustLetGoChanged();
}

void IdleController::setWatching(bool watching)
{
    if (m_watching == watching)
        return;
    m_watching = watching;
    // The idle time counts from the end of what was watched.
    if (!watching)
        m_sinceWatched.start();
    qCInfo(lcIdle) << (watching ? "something is being watched: no screensaver" : "nothing is being watched any more");
    emit watchingChanged();
}

void IdleController::setAudioPlaying(bool playing)
{
    if (playing) {
        m_audioStopped.stop();
        applyAudioPlaying(true);
    } else if (m_audioPlaying && !m_audioStopped.isActive()) {
        m_audioStopped.start();
    }
}

void IdleController::applyAudioPlaying(bool playing)
{
    if (m_audioPlaying == playing)
        return;
    m_audioPlaying = playing;
    qCInfo(lcIdle) << (playing ? "music is playing: no signal off, no suspend" : "music stopped");
    if (m_state == State::ScreenOff) {
        // Black with the signal on while it plays; once it stops, really off, and the time
        // to suspend counts from now.
        setScreenSleeping(!playing);
        m_sinceActivity.restart();
    }
    emit audioPlayingChanged();
}

IdleController::~IdleController()
{
    cancelWakeCheck();
    if (!m_screenSleeping)
        return;
    m_screenSleeping = false;
    if (!qEnvironmentVariableIsEmpty("GAMESCOPE_WAYLAND_DISPLAY"))
        QProcess::startDetached(QStringLiteral("gamescopectl"),
                                {QStringLiteral("drm_sleep_external_screen"), QStringLiteral("0")});
}

void IdleController::setCounting(bool counting)
{
    // Back before it ran out: the screen only changed hands between the shell and an app.
    if (counting)
        m_countingLost.stop();
    if (m_counting == counting)
        return;
    // Later, never in the same call: the screensaver taking the screen from an app ends up
    // here, and ending it again at once (re-entering the bindings that set this) left the
    // shell on screen while it still counted the app as shown (log, 2026-11-29).
    if (!counting) {
        if (!m_countingLost.isActive())
            m_countingLost.start();
        return;
    }
    applyCounting(true);
}

void IdleController::applyCounting(bool counting)
{
    if (m_counting == counting)
        return;
    m_counting = counting;
    // Start fresh whenever the shell comes back; never leave its screensaver up behind a game.
    m_sinceActivity.restart();
    if (!counting && m_state == State::Screensaver)
        setState(State::Active);
    emit countingChanged();
}

void IdleController::setScreensaverAfter(int seconds)
{
    saveTime(QStringLiteral("screensaverAfter"), m_screensaverAfter, seconds);
}

void IdleController::setScreenOffAfter(int seconds)
{
    saveTime(QStringLiteral("screenOffAfter"), m_screenOffAfter, seconds);
}

void IdleController::setSuspendAfter(int seconds)
{
    saveTime(QStringLiteral("suspendAfter"), m_suspendAfter, seconds);
}

void IdleController::saveTime(const QString &key, int &member, int seconds)
{
    seconds = qMax(0, seconds);
    if (member == seconds)
        return;
    member = seconds;
    QSettings settings(configPath(), QSettings::IniFormat);
    settings.setValue(QStringLiteral("idle/") + key, seconds);
    qCInfo(lcIdle) << key << "set to" << seconds << "s";
    emit timesChanged();
}

void IdleController::activity()
{
    // Between our suspend and logind's word that we're back: gamescope's input counter moves
    // once by itself as the machine resumes, before prepareForSleep(false). Taken as input, it
    // lit the screen for a moment at every resume. prepareForSleep(false) decides instead.
    if (m_suspended)
        return;
    if (m_state == State::ScreenOff && m_sinceScreenOffRequest.isValid()
        && m_sinceScreenOffRequest.elapsed() < IgnoreAfterScreenOffMs)
        return;
    if (m_state == State::ScreenOff && m_sinceResume.isValid() && m_sinceResume.elapsed() < IgnoreAfterResumeMs) {
        qCInfo(lcIdle) << "input" << m_sinceResume.elapsed() << "ms after the resume: not taken as a key";
        return;
    }
    // The screensaver is left by key presses only (see eventFilter): while it shows, the shell
    // has the screen and its keys, and some keys browse the screensaver instead of ending it.
    if (m_state == State::Screensaver) {
        m_automationWake = false;
        m_sinceActivity.restart();
        return;
    }
    wake();
}

void IdleController::wake()
{
    cancelWakeCheck();
    m_spuriousWakeWait.invalidate();
    m_resleepReason.clear();
    m_automationWake = false;
    m_ecBounceCount = 0;
    m_sinceActivity.restart();
    m_readyWindow.stop();
    if (m_sleepAsked) {
        m_sleepAsked = false;
        qCInfo(lcIdle) << "sleep called off";
    }
    m_waitingForRemote = false;
    if (m_suspended) {
        m_suspended = false;
        qCInfo(lcIdle) << "back from suspend";
    }
    if (m_state != State::Active) {
        m_sinceWake.start();
        setState(State::Active);
    }
}

void IdleController::wakeByAutomation()
{
    const bool wasScreenOff = (m_state == State::ScreenOff);
    wake();
    if (wasScreenOff) {
        m_automationWake = true;
        qCInfo(lcIdle) << "woken by automation: will return to sleep after" << AutomationIdleSleepS
                       << "s idle without user input";
    }
}

void IdleController::togglePower()
{
    const bool justWoke = m_sinceWake.isValid() && m_sinceWake.elapsed() < JustWokeMs;
    if (m_state == State::ScreenOff || justWoke)
        wake();
    else
        sleep();
}

void IdleController::sleep()
{
    qCInfo(lcIdle) << (m_remoteMustLetGo ? "sleep asked for: screen off now, asleep once the remote lets go"
                                         : "sleep asked for: screen off now, then asleep");
    screenOff();
    m_sleepAsked = true;
    sleepIfDue();
}

void IdleController::screenOff()
{
    qCInfo(lcIdle) << "screen off requested";
    m_sinceActivity.restart();
    m_sinceScreenOffRequest.start();
    setState(State::ScreenOff);
}

bool IdleController::eventFilter(QObject *watched, QEvent *event)
{
    if (event->type() == QEvent::KeyPress || event->type() == QEvent::KeyRelease) {
        // Browsing keys go to the screensaver itself: it stays, the idle time restarts.
        const int key = static_cast<QKeyEvent *>(event)->key();
        // Sent to us by the system at a resume, not pressed by anyone: it must not end the
        // remote's ready state.
        if (key == Qt::Key_WakeUp)
            return true;
        // Changing the volume doesn't end the screensaver.
        if (m_state == State::Screensaver
            && (key == Qt::Key_VolumeUp || key == Qt::Key_VolumeDown || key == Qt::Key_VolumeMute))
            return false;
        if (m_state == State::Screensaver
            && (key == Qt::Key_Left || key == Qt::Key_Right || key == Qt::Key_Return || key == Qt::Key_Enter)) {
            m_sinceActivity.restart();
            return false;
        }
        const bool waking = m_state != State::Active;
        if (event->type() == QEvent::KeyPress)
            wake();
        if (waking || (m_sinceWake.isValid() && m_sinceWake.elapsed() < SwallowAfterWakeMs))
            return true;
    }
    return QObject::eventFilter(watched, event);
}

qint64 IdleController::idleSeconds() const
{
    // Idle since the last input, or since something stopped being watched if that was later.
    qint64 seconds = m_sinceActivity.elapsed() / 1000;
    if (m_sinceWatched.isValid())
        seconds = qMin(seconds, m_sinceWatched.elapsed() / 1000);
    return seconds;
}

void IdleController::tick()
{
    if (m_state == State::ScreenOff) {
        sleepIfDue();
        return;
    }
    if (!m_counting || m_watching)
        return;
    const qint64 idleSeconds = this->idleSeconds();
    if (m_automationWake && idleSeconds >= AutomationIdleSleepS) {
        qCInfo(lcIdle) << "automation wake idle for" << AutomationIdleSleepS
                       << "s without user input: returning to sleep";
        m_automationWake = false;
        m_resleepReason = QStringLiteral("unanswered automation wake");
        sleep();
        return;
    }
    if (m_screenOffAfter > 0 && idleSeconds >= m_screenOffAfter)
        setState(State::ScreenOff);
    else if (m_state == State::Active && m_screensaverAfter > 0 && idleSeconds >= m_screensaverAfter)
        setState(State::Screensaver);
}

void IdleController::setState(State state)
{
    if (m_state == state)
        return;
    qCInfo(lcIdle) << "state" << m_state << "->" << state;
    if (state == State::ScreenOff)
        setScreenSleeping(!m_audioPlaying);
    else if (m_state == State::ScreenOff)
        setScreenSleeping(false);
    m_state = state;
    emit stateChanged();
}

void IdleController::setScreenSleeping(bool sleeping)
{
    if (m_screenSleeping == sleeping)
        return;
    m_screenSleeping = sleeping;
    sendScreenSleeping();
    if (sleeping) {
        m_sinceScreenSlept.start();
        m_screenWake.stop();
    } else {
        m_sinceScreenSlept.invalidate();
        repeatScreenWake();
    }
    emit screenSleepingChanged();
}

void IdleController::sendScreenSleeping()
{
    // gamescopectl finds gamescope through GAMESCOPE_WAYLAND_DISPLAY / XDG_RUNTIME_DIR,
    // both set in the session environment the unit reads.
    if (qEnvironmentVariableIsEmpty("GAMESCOPE_WAYLAND_DISPLAY"))
        return;
    const bool sleeping = m_screenSleeping;
    auto *process = new QProcess(this);
    connect(process, &QProcess::finished, this, [process, sleeping](int exitCode, QProcess::ExitStatus exitStatus) {
        if (exitStatus != QProcess::NormalExit || exitCode != 0)
            qCWarning(lcIdle) << "gamescopectl drm_sleep_external_screen" << (sleeping ? 1 : 0) << "failed:" << exitCode;
        process->deleteLater();
    });
    connect(process, &QProcess::errorOccurred, this, [process, sleeping](QProcess::ProcessError error) {
        qCWarning(lcIdle) << "gamescopectl drm_sleep_external_screen" << (sleeping ? 1 : 0) << "error:" << error;
        process->deleteLater();
    });
    process->start(QStringLiteral("gamescopectl"),
                   {QStringLiteral("drm_sleep_external_screen"), sleeping ? QStringLiteral("1") : QStringLiteral("0")});
}

void IdleController::repeatScreenWake()
{
    m_screenWakeRepeats = ScreenWakeRepeats;
    m_screenWake.start();
}

void IdleController::takeSuspendKey()
{
    auto call = QDBusMessage::createMethodCall(QStringLiteral("org.freedesktop.login1"),
                                               QStringLiteral("/org/freedesktop/login1"),
                                               QStringLiteral("org.freedesktop.login1.Manager"), QStringLiteral("Inhibit"));
    call << QStringLiteral("handle-suspend-key") << QStringLiteral("tvshell")
         << QStringLiteral("The remote's Power turns the screen off and pauses what plays before sleeping") << QStringLiteral("block");
    auto *watcher = new QDBusPendingCallWatcher(QDBusConnection::systemBus().asyncCall(call), this);
    connect(watcher, &QDBusPendingCallWatcher::finished, this, [this](QDBusPendingCallWatcher *finished) {
        const QDBusPendingReply<QDBusUnixFileDescriptor> reply = *finished;
        finished->deleteLater();
        if (!reply.isValid()) {
            qCWarning(lcIdle) << "could not take the suspend key from logind:" << reply.error().message();
            return;
        }
        m_suspendKeyLock = reply.value();
        qCInfo(lcIdle) << "took the suspend key from logind";
    });
}

void IdleController::sleepIfDue()
{
    // Nothing during the ready window or wake-reason check either: what woke us isn't known yet.
    if (m_state != State::ScreenOff || m_suspended || m_audioPlaying || m_watching
        || m_readyWindow.isActive() || m_wakeCheckDelay.isActive() || m_wakeCheck)
        return;
    // Asked for (Power, the menu, a wake by the remote alone, or a spurious Wi-Fi wake), or
    // the idle chain's time is up. The idle chain only counts while the shell has the screen;
    // asked for, it sleeps whatever is on screen.
    const bool idleDue = m_counting && m_suspendAfter > 0 && idleSeconds() >= m_suspendAfter;
    if (!m_sleepAsked && !idleDue)
        return;
    if (m_sinceScreenSlept.isValid() && m_sinceScreenSlept.elapsed() < ScreenOffBeforeSuspendMs)
        return;
    if (m_spuriousWakeWait.isValid() && m_spuriousWakeWait.elapsed() < SpuriousWakeResleepMs)
        return;
    if (m_remoteMustLetGo && (m_remoteConnected || m_letGoGrace.isActive())) {
        if (!m_waitingForRemote) {
            m_waitingForRemote = true;
            qCInfo(lcIdle) << "sleep is due; waiting for the remote to let go";
        }
        return;
    }
    const QString reason = !m_resleepReason.isEmpty()
        ? m_resleepReason
        : (m_sleepAsked ? QStringLiteral("asked for")
                        : QStringLiteral("idle for %1 s").arg(m_suspendAfter));
    suspend(reason);
}

void IdleController::suspend(const QString &reason)
{
    qCInfo(lcIdle).noquote() << "suspending:" << reason << "with the screen off";
    m_suspended = true;
    m_waitingForRemote = false;
    auto call = QDBusMessage::createMethodCall(QStringLiteral("org.freedesktop.login1"),
                                               QStringLiteral("/org/freedesktop/login1"),
                                               QStringLiteral("org.freedesktop.login1.Manager"), QStringLiteral("Suspend"));
    call << false;
    auto *watcher = new QDBusPendingCallWatcher(QDBusConnection::systemBus().asyncCall(call), this);
    connect(watcher, &QDBusPendingCallWatcher::finished, this, [this](QDBusPendingCallWatcher *watcher) {
        watcher->deleteLater();
        if (!watcher->isError())
            return;
        // Not suspended after all: input has to count again, and sleepIfDue may try later.
        qCWarning(lcIdle) << "logind didn't suspend:" << watcher->error().message();
        m_suspended = false;
    });
}
