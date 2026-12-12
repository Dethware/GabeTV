#include "Client.h"

#include <QCoreApplication>
#include <QDBusConnection>
#include <QDBusInterface>
#include <QDBusReply>
#include <QEventLoop>
#include <QJsonArray>
#include <QJsonDocument>
#include <QTextStream>
#include <QTimer>

namespace {

const QString Service = QStringLiteral("local.tvlink");
const QString Path = QStringLiteral("/local/tvlink");

const char *const Usage = R"(tvlink: the TV over its cable. Commands for the running service:

  status                        connected, power, volume, mute, the app in front
  on | off                      turn the TV on (from standby, or the picture back on) or off
  screen on|off                 the picture only; the TV and its HDMI link stay on
  volume <0-100>
  mute on|off
  input <HDMI_1..HDMI_4>
  button <NAME>...              remote buttons: UP DOWN LEFT RIGHT ENTER BACK HOME MENU 0..9 ...
  toast <text>                  a short message on the TV
  settings <category> <key>...  read settings, e.g. settings picture backlight pictureMode
  set <category> <key> <value>  change one, e.g. set picture backlight 28
  request <ssap://...> [json]   any request, for trying things out
  pair                          the TV shows its pairing prompt; accept it with its remote

"tvlink serve" is the service itself (tvlink.service).
)";

QTextStream &out()
{
    static QTextStream stream(stdout);
    return stream;
}

QTextStream &err()
{
    static QTextStream stream(stderr);
    return stream;
}

bool onOff(const QString &word, bool *value)
{
    if (word == QLatin1String("on") || word == QLatin1String("true") || word == QLatin1String("1"))
        *value = true;
    else if (word == QLatin1String("off") || word == QLatin1String("false") || word == QLatin1String("0"))
        *value = false;
    else
        return false;
    return true;
}

// A bare word is a string; anything that already is JSON stays as it is.
QString asJson(const QString &value)
{
    const QJsonDocument parsed = QJsonDocument::fromJson(QStringLiteral("[%1]").arg(value).toUtf8());
    if (parsed.isArray() && parsed.array().size() == 1)
        return value;
    return QString::fromUtf8(QJsonDocument(QJsonArray{value}).toJson(QJsonDocument::Compact)).mid(1).chopped(1);
}

QString pretty(const QString &json)
{
    return QString::fromUtf8(QJsonDocument::fromJson(json.toUtf8()).toJson(QJsonDocument::Indented)).trimmed();
}

int finish(const QDBusMessage &reply)
{
    if (reply.type() == QDBusMessage::ErrorMessage) {
        err() << "tvlink: " << reply.errorMessage() << Qt::endl;
        return 1;
    }
    if (!reply.arguments().isEmpty() && reply.arguments().first().typeId() == QMetaType::QString) {
        const QString text = reply.arguments().first().toString();
        if (!text.isEmpty())
            out() << pretty(text) << Qt::endl;
    }
    return 0;
}

int status(QDBusInterface &tv)
{
    QDBusInterface properties(Service, Path, QStringLiteral("org.freedesktop.DBus.Properties"), QDBusConnection::sessionBus());
    const QDBusReply<QVariantMap> all = properties.call(QStringLiteral("GetAll"), tv.interface());
    if (!all.isValid()) {
        err() << "tvlink: " << all.error().message() << Qt::endl;
        return 1;
    }
    const QVariantMap p = all.value();
    const int volume = p.value(QStringLiteral("Volume")).toInt();
    out() << "connected: " << (p.value(QStringLiteral("Connected")).toBool() ? "yes" : "no") << '\n'
          << "power:     " << p.value(QStringLiteral("Power")).toString() << '\n'
          << "volume:    " << (volume < 0 ? QStringLiteral("unknown") : QString::number(volume))
          << (p.value(QStringLiteral("Muted")).toBool() ? " (muted)" : "") << '\n'
          << "in front:  " << p.value(QStringLiteral("App")).toString() << Qt::endl;
    return 0;
}

// The receiver of the service's Paired signal.
class PairWaiter : public QObject
{
    Q_OBJECT

public:
    std::function<void(bool, const QString &)> done;

public slots:
    void paired(bool ok, const QString &error) { done(ok, error); }
};

int pair(QDBusInterface &tv)
{
    int result = 1;
    QEventLoop loop;
    PairWaiter receiver;
    receiver.done = [&](bool ok, const QString &error) {
        if (ok)
            out() << "paired; the key is kept on this machine" << Qt::endl;
        else
            err() << "tvlink: pairing failed: " << error << Qt::endl;
        result = ok ? 0 : 1;
        loop.quit();
    };
    QDBusConnection::sessionBus().connect(Service, Path, tv.interface(), QStringLiteral("Paired"), &receiver,
                                          SLOT(paired(bool, QString)));
    const QDBusMessage reply = tv.call(QStringLiteral("Pair"));
    if (reply.type() == QDBusMessage::ErrorMessage)
        return finish(reply);
    out() << "Accept the prompt on the TV with its remote (waiting up to two minutes)..." << Qt::endl;
    QTimer::singleShot(120000, &loop, [&] {
        err() << "tvlink: no answer from the TV" << Qt::endl;
        loop.quit();
    });
    loop.exec();
    return result;
}

} // namespace

int runClient(const QStringList &arguments)
{
    const QString command = arguments.value(0);
    if (command.isEmpty() || command == QLatin1String("help") || command == QLatin1String("--help")) {
        out() << Usage;
        out().flush();
        return command.isEmpty() ? 1 : 0;
    }

    QDBusInterface tv(Service, Path, Service, QDBusConnection::sessionBus());
    if (!tv.isValid()) {
        err() << "tvlink: the service isn't running (systemctl --user status tvlink)" << Qt::endl;
        return 1;
    }
    tv.setTimeout(20000);

    const QStringList rest = arguments.mid(1);
    bool flag = false;
    if (command == QLatin1String("status"))
        return status(tv);
    if (command == QLatin1String("pair"))
        return pair(tv);
    if (command == QLatin1String("on") && rest.isEmpty())
        return finish(tv.call(QStringLiteral("TurnOn")));
    if (command == QLatin1String("off") && rest.isEmpty())
        return finish(tv.call(QStringLiteral("TurnOff")));
    if (command == QLatin1String("screen") && rest.size() == 1 && onOff(rest[0], &flag))
        return finish(tv.call(QStringLiteral("SetScreen"), flag));
    if (command == QLatin1String("volume") && rest.size() == 1)
        return finish(tv.call(QStringLiteral("SetVolume"), rest[0].toInt()));
    if (command == QLatin1String("mute") && rest.size() == 1 && onOff(rest[0], &flag))
        return finish(tv.call(QStringLiteral("SetMuted"), flag));
    if (command == QLatin1String("input") && rest.size() == 1)
        return finish(tv.call(QStringLiteral("SwitchInput"), rest[0]));
    if (command == QLatin1String("button") && !rest.isEmpty()) {
        for (const QString &name : rest)
            if (const int failed = finish(tv.call(QStringLiteral("PressButton"), name.toUpper())))
                return failed;
        return 0;
    }
    if (command == QLatin1String("toast") && !rest.isEmpty())
        return finish(tv.call(QStringLiteral("ShowToast"), rest.join(QLatin1Char(' '))));
    if (command == QLatin1String("settings") && rest.size() >= 2)
        return finish(tv.call(QStringLiteral("ReadSettings"), rest[0], rest.mid(1)));
    if (command == QLatin1String("set") && rest.size() == 3)
        return finish(tv.call(QStringLiteral("WriteSetting"), rest[0], rest[1], asJson(rest[2])));
    if (command == QLatin1String("request") && (rest.size() == 1 || rest.size() == 2))
        return finish(tv.call(QStringLiteral("Request"), rest[0], rest.value(1)));

    err() << "tvlink: don't know \"" << arguments.join(QLatin1Char(' ')) << "\"; tvlink help lists the commands"
          << Qt::endl;
    return 1;
}

#include "Client.moc"
