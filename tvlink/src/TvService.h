#pragma once

#include <QDBusContext>
#include <QJsonObject>
#include <QObject>
#include <QString>
#include <QStringList>
#include <QVariant>

#include <functional>

class ButtonSocket;
class Ssap;
class WakeOnLan;

// What the rest of the machine sees of the TV, on the session bus:
//
//   busctl --user introspect local.tvlink /local/tvlink
//
// The properties follow the TV as it changes (Ssap subscriptions): they are what the TV
// says, not what was last asked of it. They are announced with PropertiesChanged. A TV
// that can't be reached shows Connected false and Power "unreachable"; the rest keep
// their last values.
//
// The methods answer once the TV has (or with an error saying why not). Request is for
// trying things out (tvlink request ...), not for the shell to depend on.
class TvService : public QObject, protected QDBusContext
{
    Q_OBJECT
    Q_CLASSINFO("D-Bus Interface", "local.tvlink")
    // Registered with the TV and talking to it.
    Q_PROPERTY(bool Connected READ connected)
    // "on", "screen-off" (picture off, the TV and HDMI still on), "standby", "unreachable".
    Q_PROPERTY(QString Power READ power)
    // The sound output's level, 0 to 100: the soundbar's, over ARC. -1 until known.
    Q_PROPERTY(int Volume READ volume)
    Q_PROPERTY(bool Muted READ muted)
    // The TV app in front: "com.webos.app.hdmi3" is the machine's input.
    Q_PROPERTY(QString App READ app)

public:
    TvService(Ssap *ssap, ButtonSocket *buttons, WakeOnLan *wake, QObject *parent = nullptr);

    bool connected() const;
    QString power() const { return m_power; }
    int volume() const { return m_volume; }
    bool muted() const { return m_muted; }
    QString app() const { return m_app; }

public slots:
    // From standby by Wake-on-LAN; from screen-off by turning the picture back on.
    Q_SCRIPTABLE void TurnOn();
    Q_SCRIPTABLE void TurnOff();
    // The picture off and on with the TV staying on: the HDMI link stays up (HDMI-CEC
    // standby drops it).
    Q_SCRIPTABLE void SetScreen(bool on);
    Q_SCRIPTABLE void SetVolume(int volume);
    Q_SCRIPTABLE void SetMuted(bool muted);
    // "HDMI_1" to "HDMI_4".
    Q_SCRIPTABLE void SwitchInput(const QString &input);
    Q_SCRIPTABLE void PressButton(const QString &name);
    Q_SCRIPTABLE void ShowToast(const QString &message);
    // JSON of the asked keys, e.g. ("picture", ["backlight", "pictureMode"]).
    Q_SCRIPTABLE QString ReadSettings(const QString &category, const QStringList &keys);
    // One key; the value as JSON ("28", "\"expert1\""). Answers once the TV took the call;
    // read the setting again to see it changed.
    Q_SCRIPTABLE void WriteSetting(const QString &category, const QString &key, const QString &value);
    // Any request, JSON in and out.
    Q_SCRIPTABLE QString Request(const QString &uri, const QString &payload);
    // Puts the TV's pairing prompt up; Paired says how it went.
    Q_SCRIPTABLE void Pair();

signals:
    Q_SCRIPTABLE void Paired(bool ok, const QString &error);

private:
    // Sends uri with payload and answers the D-Bus call when the TV has; reply turns the
    // TV's answer into the call's (nothing for a void method).
    void call(const QString &uri, const QJsonObject &payload,
              std::function<QVariant(const QJsonObject &)> reply = nullptr);
    void onPowerState(const QJsonObject &payload);
    void onVolume(const QJsonObject &payload);
    void announce(const QString &property, const QVariant &value);

    Ssap *m_ssap;
    ButtonSocket *m_buttons;
    WakeOnLan *m_wake;
    QString m_power = QStringLiteral("unreachable");
    int m_volume = -1;
    bool m_muted = false;
    QString m_app;
};
