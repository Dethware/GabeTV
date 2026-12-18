#include "TvPower.h"

#include <QDBusConnection>
#include <QDBusMessage>
#include <QDBusPendingCallWatcher>
#include <QDBusPendingReply>
#include <QDir>
#include <QFile>
#include <QLoggingCategory>

Q_LOGGING_CATEGORY(lcTv, "tvshell.tv")

namespace {

const QString Service = QStringLiteral("com.steampowered.CecDaemon1");
// cecd's one CEC adapter (/dev/cec0).
const QString Device = QStringLiteral("/com/steampowered/CecDaemon1/Devices/Cec0");
const QString Interface = QStringLiteral("com.steampowered.CecDaemon1.CecDevice1");
// The TV's CEC logical address.
constexpr uchar TvAddress = 0;
// CEC Give Device Power Status, answered by Report Power Status: 0 on, 1 standby,
// 2 on its way on, 3 on its way to standby.
constexpr uchar GiveDevicePowerStatus = 0x8F;
constexpr uchar ReportPowerStatus = 0x90;
constexpr uchar PowerOn = 0;
constexpr uchar PowerStandby = 1;
constexpr quint16 AnswerTimeoutMs = 1000;
// No physical address (cecd's PhysicalAddress while the HDMI link is down).
constexpr quint16 NoPhysicalAddress = 0xFFFF;

constexpr int LinkCheckMs = 250;
// After a resume: at least this long, and at most this long waiting for the link.
constexpr int ResumeSettleMs = 2000;
constexpr int LinkWaitMaxMs = 10000;
constexpr int PowerCheckMs = 1500;
// Standby this long after a wake, asked twice: the wake went unheeded.
constexpr int StandbyAfterWakeMs = 4000;
constexpr int MaxWakes = 4;
constexpr int GiveUpMs = 45000;

} // namespace

TvPower::TvPower(QObject *parent)
    : QObject(parent)
{
    m_linkTimer.setInterval(LinkCheckMs);
    connect(&m_linkTimer, &QTimer::timeout, this, &TvPower::checkLink);
    m_checkTimer.setInterval(PowerCheckMs);
    connect(&m_checkTimer, &QTimer::timeout, this, &TvPower::checkPower);

    QDBusConnection::systemBus().connect(QStringLiteral("org.freedesktop.login1"),
                                         QStringLiteral("/org/freedesktop/login1"),
                                         QStringLiteral("org.freedesktop.login1.Manager"),
                                         QStringLiteral("PrepareForSleep"), this, SLOT(prepareForSleep(bool)));
    // Once `on` has its first value: a shell (re)started while the TV was in standby (a
    // deploy during screen off) would otherwise leave it there, since only changes are sent.
    QTimer::singleShot(0, this, [this] {
        if (m_on)
            startWake("started with the screen on");
    });
}

void TvPower::prepareForSleep(bool start)
{
    if (start) {
        stopWake();
        return;
    }
    m_sinceResume.start();
    // After IdleController has heard of the resume too: it may keep the screen off.
    QTimer::singleShot(0, this, [this] {
        if (m_on)
            startWake("resumed with the screen on");
    });
}

void TvPower::setOn(bool on)
{
    if (m_on == on)
        return;
    m_on = on;
    emit onChanged();
    if (on) {
        startWake("turning the TV on");
    } else {
        stopWake();
        qCInfo(lcTv) << "sending the TV to standby";
        call(QStringLiteral("Standby"), {QVariant::fromValue(TvAddress)});
    }
}

void TvPower::startWake(const char *why)
{
    stopWake();
    m_wakes = 0;
    m_sinceFirstWake.invalidate();
    m_sinceWaitStart.start();
    const bool resumedJustNow = m_sinceResume.isValid() && m_sinceResume.elapsed() < LinkWaitMaxMs;
    qCInfo(lcTv) << why << (resumedJustNow ? "- once the link is there" : "");
    m_linkTimer.start();
    if (!resumedJustNow)
        checkLink();
}

void TvPower::stopWake()
{
    m_linkTimer.stop();
    m_checkTimer.stop();
}

void TvPower::checkLink()
{
    if (m_sinceWaitStart.elapsed() >= LinkWaitMaxMs) {
        qCWarning(lcTv) << "no link after" << LinkWaitMaxMs << "ms: waking the TV anyway";
        m_linkTimer.stop();
        sendWake();
        return;
    }
    const bool settled = !m_sinceResume.isValid() || m_sinceResume.elapsed() >= ResumeSettleMs;
    if (!settled || m_checkingLink || !hdmiConnected())
        return;
    m_checkingLink = true;
    QDBusMessage message = QDBusMessage::createMethodCall(Service, Device,
                                                          QStringLiteral("org.freedesktop.DBus.Properties"),
                                                          QStringLiteral("GetAll"));
    message.setArguments({Interface});
    auto *watcher = new QDBusPendingCallWatcher(QDBusConnection::sessionBus().asyncCall(message, 200), this);
    connect(watcher, &QDBusPendingCallWatcher::finished, this, [this](QDBusPendingCallWatcher *finished) {
        const QDBusPendingReply<QVariantMap> reply = *finished;
        finished->deleteLater();
        m_checkingLink = false;
        const bool settled = !m_sinceResume.isValid() || m_sinceResume.elapsed() >= ResumeSettleMs;
        if (!m_linkTimer.isActive() || !settled || !reply.isValid())
            return;
        const QVariantMap properties = reply.value();
        const QVariant physical = properties.value(QStringLiteral("PhysicalAddress"));
        const QVariant logical = properties.value(QStringLiteral("LogicalAddresses"));
        const bool ready = physical.isValid() && physical.toUInt() != NoPhysicalAddress
                           && !logical.toByteArray().isEmpty();
        if (!ready)
            return;
        qCInfo(lcTv) << "the link is there after" << m_sinceWaitStart.elapsed() << "ms";
        m_linkTimer.stop();
        sendWake();
    });
}

// Wake: Image View On and Active Source, so the TV also switches to this input.
void TvPower::sendWake()
{
    ++m_wakes;
    m_standbyAnswers = 0;
    if (!m_sinceFirstWake.isValid())
        m_sinceFirstWake.start();
    m_sinceWake.start();
    call(QStringLiteral("Wake"), {});
    m_checkTimer.start();
}

void TvPower::checkPower()
{
    if (!m_on) {
        stopWake();
        return;
    }
    if (m_sinceFirstWake.elapsed() >= GiveUpMs) {
        qCWarning(lcTv) << "the TV hasn't reported on" << GiveUpMs / 1000 << "s after the first wake: giving up";
        stopWake();
        return;
    }
    if (m_asking)
        return;
    m_asking = true;
    QDBusMessage message = QDBusMessage::createMethodCall(Service, Device, Interface,
                                                          QStringLiteral("SendReceiveRawMessage"));
    message.setArguments({QVariant::fromValue(QByteArray(1, char(GiveDevicePowerStatus))),
                          QVariant::fromValue(TvAddress), QVariant::fromValue(ReportPowerStatus),
                          QVariant::fromValue(AnswerTimeoutMs)});
    auto *watcher = new QDBusPendingCallWatcher(QDBusConnection::sessionBus().asyncCall(message), this);
    connect(watcher, &QDBusPendingCallWatcher::finished, this, [this](QDBusPendingCallWatcher *watcher) {
        watcher->deleteLater();
        m_asking = false;
        if (!m_checkTimer.isActive())
            return;
        // No answer: on its way (its link down) or busy. Ask again.
        const QDBusPendingReply<QByteArray> reply = *watcher;
        if (reply.isError() || reply.value().size() < 2)
            return;
        const uchar status = uchar(reply.value().at(1));
        if (status == PowerOn) {
            qCInfo(lcTv) << "the TV is on," << m_sinceFirstWake.elapsed() << "ms after the first wake, wakes sent:" << m_wakes;
            stopWake();
        } else if (status == PowerStandby && ++m_standbyAnswers >= 2 && m_sinceWake.elapsed() >= StandbyAfterWakeMs) {
            if (m_wakes >= MaxWakes) {
                qCWarning(lcTv) << "the TV stays in standby after" << m_wakes << "wakes: giving up";
                stopWake();
                return;
            }
            qCWarning(lcTv) << "the TV is still in standby" << m_sinceWake.elapsed() << "ms after the wake: waking it again";
            sendWake();
        }
    });
}

bool TvPower::hdmiConnected() const
{
    const QDir drm(QStringLiteral("/sys/class/drm"));
    for (const QString &connector : drm.entryList({QStringLiteral("card*-HDMI-*")}, QDir::Dirs | QDir::System)) {
        QFile status(drm.filePath(connector + QStringLiteral("/status")));
        if (status.open(QIODevice::ReadOnly) && status.readAll().trimmed() == "connected")
            return true;
    }
    return false;
}

void TvPower::call(const QString &method, const QVariantList &arguments)
{
    QDBusMessage message = QDBusMessage::createMethodCall(Service, Device, Interface, method);
    message.setArguments(arguments);
    auto *watcher = new QDBusPendingCallWatcher(QDBusConnection::sessionBus().asyncCall(message), this);
    connect(watcher, &QDBusPendingCallWatcher::finished, this, [method](QDBusPendingCallWatcher *watcher) {
        watcher->deleteLater();
        if (watcher->isError())
            qCWarning(lcTv) << "cecd" << method << "failed:" << watcher->error().message();
    });
}
