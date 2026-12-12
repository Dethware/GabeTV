#include "TvService.h"

#include "ButtonSocket.h"
#include "Ssap.h"
#include "WakeOnLan.h"

#include <QDBusConnection>
#include <QDBusMessage>
#include <QJsonArray>
#include <QJsonDocument>
#include <QLoggingCategory>

Q_LOGGING_CATEGORY(lcService, "tvlink.service")

namespace {

const QString Path = QStringLiteral("/local/tvlink");
const QString Interface = QStringLiteral("local.tvlink");
const QString ErrorName = QStringLiteral("local.tvlink.Error");

QString toJson(const QJsonObject &object)
{
    return QString::fromUtf8(QJsonDocument(object).toJson(QJsonDocument::Compact));
}

} // namespace

TvService::TvService(Ssap *ssap, ButtonSocket *buttons, WakeOnLan *wake, QObject *parent)
    : QObject(parent)
    , m_ssap(ssap)
    , m_buttons(buttons)
    , m_wake(wake)
{
    connect(m_ssap, &Ssap::connectedChanged, this, [this](bool connected) {
        announce(QStringLiteral("Connected"), connected);
        if (connected) {
            // The neighbour table has the TV's hardware address now, fresh.
            m_wake->learn();
        } else if (m_power != QLatin1String("unreachable")) {
            m_power = QStringLiteral("unreachable");
            announce(QStringLiteral("Power"), m_power);
        }
    });

    m_ssap->subscribe(QStringLiteral("ssap://com.webos.service.tvpower/power/getPowerState"), {},
                      [this](const QJsonObject &payload, const QString &error) {
                          if (error.isEmpty())
                              onPowerState(payload);
                      });
    m_ssap->subscribe(QStringLiteral("ssap://audio/getVolume"), {},
                      [this](const QJsonObject &payload, const QString &error) {
                          if (error.isEmpty())
                              onVolume(payload);
                      });
    m_ssap->subscribe(QStringLiteral("ssap://com.webos.applicationManager/getForegroundAppInfo"), {},
                      [this](const QJsonObject &payload, const QString &error) {
                          const QString app = payload.value(QStringLiteral("appId")).toString();
                          if (error.isEmpty() && app != m_app) {
                              m_app = app;
                              qCInfo(lcService) << "in front on the TV:" << app;
                              announce(QStringLiteral("App"), app);
                          }
                      });
}

bool TvService::connected() const
{
    return m_ssap->isConnected();
}

void TvService::onPowerState(const QJsonObject &payload)
{
    // Seen: "Active", "Screen Off". LG also names "Active Standby", "Suspend" and "Power
    // Off", and "processing" says where it is going ("Request Power Off" ...).
    const QString state = payload.value(QStringLiteral("state")).toString();
    const QString processing = payload.value(QStringLiteral("processing")).toString();
    QString power;
    if (state == QLatin1String("Screen Off"))
        power = QStringLiteral("screen-off");
    else if (state == QLatin1String("Active") || state == QLatin1String("Screen Saver"))
        power = processing.contains(QLatin1String("Off")) || processing.contains(QLatin1String("Standby"))
                        || processing.contains(QLatin1String("Suspend"))
                    ? QStringLiteral("standby")
                    : QStringLiteral("on");
    else
        power = QStringLiteral("standby");
    qCInfo(lcService) << "TV power state:" << state << processing << "->" << power;
    if (power != m_power) {
        m_power = power;
        announce(QStringLiteral("Power"), power);
    }
}

void TvService::onVolume(const QJsonObject &payload)
{
    // Newer firmware nests it in volumeStatus, older has it at the top.
    const QJsonObject status = payload.value(QStringLiteral("volumeStatus")).toObject();
    const int volume = status.contains(QStringLiteral("volume"))
                           ? status.value(QStringLiteral("volume")).toInt()
                           : payload.value(QStringLiteral("volume")).toInt(-1);
    const bool muted = status.contains(QStringLiteral("muteStatus"))
                           ? status.value(QStringLiteral("muteStatus")).toBool()
                           : payload.value(QStringLiteral("muted")).toBool(payload.value(QStringLiteral("mute")).toBool());
    if (volume != m_volume) {
        m_volume = volume;
        announce(QStringLiteral("Volume"), volume);
    }
    if (muted != m_muted) {
        m_muted = muted;
        announce(QStringLiteral("Muted"), muted);
    }
}

void TvService::announce(const QString &property, const QVariant &value)
{
    QDBusMessage signal = QDBusMessage::createSignal(Path, QStringLiteral("org.freedesktop.DBus.Properties"),
                                                     QStringLiteral("PropertiesChanged"));
    signal << Interface << QVariantMap{{property, value}} << QStringList();
    QDBusConnection::sessionBus().send(signal);
}

void TvService::call(const QString &uri, const QJsonObject &payload, std::function<QVariant(const QJsonObject &)> reply)
{
    if (!calledFromDBus()) {
        m_ssap->request(uri, payload, [uri](const QJsonObject &, const QString &error) {
            if (!error.isEmpty())
                qCWarning(lcService) << uri << "failed:" << error;
        });
        return;
    }
    setDelayedReply(true);
    m_ssap->request(uri, payload, [uri, message = message(), reply](const QJsonObject &answer, const QString &error) {
        if (!error.isEmpty()) {
            qCWarning(lcService) << uri << "failed:" << error;
            QDBusConnection::sessionBus().send(message.createErrorReply(ErrorName, error));
            return;
        }
        QDBusConnection::sessionBus().send(reply ? message.createReply(reply(answer)) : message.createReply());
    });
}

void TvService::TurnOn()
{
    if (m_power == QLatin1String("screen-off")) {
        SetScreen(true);
        return;
    }
    if (m_power == QLatin1String("on"))
        return;
    if (!m_wake->send() && calledFromDBus())
        sendErrorReply(ErrorName, QStringLiteral("couldn't send the wake-up (see the service's log)"));
}

void TvService::TurnOff()
{
    call(QStringLiteral("ssap://system/turnOff"), {});
}

void TvService::SetScreen(bool on)
{
    call(on ? QStringLiteral("ssap://com.webos.service.tvpower/power/turnOnScreen")
            : QStringLiteral("ssap://com.webos.service.tvpower/power/turnOffScreen"),
         {{QStringLiteral("standbyMode"), QStringLiteral("active")}});
}

void TvService::SetVolume(int volume)
{
    call(QStringLiteral("ssap://audio/setVolume"), {{QStringLiteral("volume"), qBound(0, volume, 100)}});
}

void TvService::SetMuted(bool muted)
{
    call(QStringLiteral("ssap://audio/setMute"), {{QStringLiteral("mute"), muted}});
}

void TvService::SwitchInput(const QString &input)
{
    call(QStringLiteral("ssap://tv/switchInput"), {{QStringLiteral("inputId"), input}});
}

void TvService::PressButton(const QString &name)
{
    if (!m_ssap->isConnected() && calledFromDBus()) {
        sendErrorReply(ErrorName, QStringLiteral("not connected to the TV"));
        return;
    }
    m_buttons->press(name);
}

void TvService::ShowToast(const QString &message)
{
    call(QStringLiteral("ssap://system.notifications/createToast"), {{QStringLiteral("message"), message}});
}

QString TvService::ReadSettings(const QString &category, const QStringList &keys)
{
    call(QStringLiteral("ssap://settings/getSystemSettings"),
         {{QStringLiteral("category"), category}, {QStringLiteral("keys"), QJsonArray::fromStringList(keys)}},
         [](const QJsonObject &answer) {
             return QVariant(toJson(answer.value(QStringLiteral("settings")).toObject()));
         });
    return {};
}

void TvService::WriteSetting(const QString &category, const QString &key, const QString &value)
{
    const QJsonDocument parsed = QJsonDocument::fromJson(QStringLiteral("[%1]").arg(value).toUtf8());
    if (!parsed.isArray() || parsed.array().size() != 1) {
        if (calledFromDBus())
            sendErrorReply(ErrorName, QStringLiteral("the value must be JSON: 28, \"expert1\", true"));
        return;
    }
    const QJsonObject params{
        {QStringLiteral("category"), category},
        {QStringLiteral("settings"), QJsonObject{{key, parsed.array().first()}}},
    };
    qCInfo(lcService) << "setting" << category << key << "to" << value;
    if (!calledFromDBus()) {
        m_ssap->luna(QStringLiteral("com.webos.settingsservice/setSystemSettings"), params, [](auto &&, auto &&) {});
        return;
    }
    setDelayedReply(true);
    m_ssap->luna(QStringLiteral("com.webos.settingsservice/setSystemSettings"), params,
                 [message = message()](const QJsonObject &, const QString &error) {
                     QDBusConnection::sessionBus().send(error.isEmpty() ? message.createReply()
                                                                        : message.createErrorReply(ErrorName, error));
                 });
}

QString TvService::Request(const QString &uri, const QString &payload)
{
    const QJsonDocument parsed = QJsonDocument::fromJson(payload.isEmpty() ? QByteArrayLiteral("{}") : payload.toUtf8());
    if (!parsed.isObject()) {
        if (calledFromDBus())
            sendErrorReply(ErrorName, QStringLiteral("the payload must be a JSON object"));
        return {};
    }
    call(uri, parsed.object(), [](const QJsonObject &answer) { return QVariant(toJson(answer)); });
    return {};
}

void TvService::Pair()
{
    qCInfo(lcService) << "pairing: the TV is asked to show its prompt";
    m_ssap->pair([this](const QJsonObject &, const QString &error) {
        qCInfo(lcService) << "pairing" << (error.isEmpty() ? QStringLiteral("accepted") : QStringLiteral("failed: ") + error);
        emit Paired(error.isEmpty(), error);
    });
}
