#include "RemoteLink.h"

#include <QDBusArgument>
#include <QDBusConnection>
#include <QDBusMetaType>
#include <QDBusObjectPath>
#include <QDBusPendingCallWatcher>
#include <QDBusPendingReply>
#include <QLoggingCategory>
#include <QSet>
#include <QTimer>

Q_LOGGING_CATEGORY(lcRemoteLink, "tvshell.remote")

namespace {

using InterfaceMap = QMap<QString, QVariantMap>;
using ObjectMap = QMap<QDBusObjectPath, InterfaceMap>;

const QString Bluez = QStringLiteral("org.bluez");
const QString Device = QStringLiteral("org.bluez.Device1");
const QString ObjectManager = QStringLiteral("org.freedesktop.DBus.ObjectManager");
const QString Properties = QStringLiteral("org.freedesktop.DBus.Properties");

// Android TV Voice, the service that makes a remote a TV remote here.
const QString VoiceServiceUuid = QStringLiteral("ab5e0001-5a21-4f05-bc7d-af01f617b664");

bool isRemote(const QVariantMap &device)
{
    return device.value(QStringLiteral("Paired")).toBool()
        && device.value(QStringLiteral("UUIDs")).toStringList().contains(VoiceServiceUuid);
}

// The Chromecast with Google TV remote, by its Device1.Modalias ("bluetooth:v18D1p9450d…").
bool isChromecastRemote(const QVariantMap &device)
{
    return device.value(QStringLiteral("Modalias")).toString().startsWith(QStringLiteral("bluetooth:v18D1p9450"));
}

} // namespace

RemoteLink::RemoteLink(QObject *parent)
    : QObject(parent)
{
    qDBusRegisterMetaType<InterfaceMap>();
    qDBusRegisterMetaType<ObjectMap>();

    QDBusConnection bus = QDBusConnection::systemBus();
    bus.connect(Bluez, QStringLiteral("/"), ObjectManager, QStringLiteral("InterfacesAdded"), this,
                SLOT(interfacesAdded(QDBusMessage)));
    bus.connect(Bluez, QStringLiteral("/"), ObjectManager, QStringLiteral("InterfacesRemoved"), this,
                SLOT(interfacesRemoved(QDBusMessage)));
    find();
}

void RemoteLink::find()
{
    if (m_finding) {
        m_findAgain = true;
        return;
    }
    m_finding = true;
    auto call = QDBusMessage::createMethodCall(Bluez, QStringLiteral("/"), ObjectManager, QStringLiteral("GetManagedObjects"));
    auto *watcher = new QDBusPendingCallWatcher(QDBusConnection::systemBus().asyncCall(call), this);
    connect(watcher, &QDBusPendingCallWatcher::finished, this, [this](QDBusPendingCallWatcher *finished) {
        const QDBusPendingReply<ObjectMap> reply = *finished;
        finished->deleteLater();
        m_finding = false;
        if (!reply.isValid()) {
            qCWarning(lcRemoteLink) << "bluez:" << reply.error().message();
        } else {
            const ObjectMap objects = reply.value();
            QSet<QString> seen;
            for (auto it = objects.cbegin(); it != objects.cend(); ++it) {
                const QVariantMap device = it.value().value(Device);
                if (device.isEmpty() || !isRemote(device))
                    continue;
                const QString path = it.key().path();
                seen.insert(path);
                Remote remote{
                    device.value(QStringLiteral("Name")).toString(),
                    device.value(QStringLiteral("Connected")).toBool(),
                    isChromecastRemote(device),
                };
                if (!m_remotes.contains(path)) {
                    // An empty path in connect() doesn't match all objects: watch each device itself.
                    QDBusConnection::systemBus().connect(Bluez, path, Properties, QStringLiteral("PropertiesChanged"),
                                                         this, SLOT(propertiesChanged(QDBusMessage)));
                    qCInfo(lcRemoteLink) << "remote" << remote.name << "at" << path
                                         << (remote.mustLetGo ? "(must let go before sleep)" : "");
                }
                m_remotes.insert(path, remote);
            }
            for (auto it = m_remotes.begin(); it != m_remotes.end();) {
                if (seen.contains(it.key())) {
                    ++it;
                    continue;
                }
                QDBusConnection::systemBus().disconnect(Bluez, it.key(), Properties, QStringLiteral("PropertiesChanged"),
                                                        this, SLOT(propertiesChanged(QDBusMessage)));
                it = m_remotes.erase(it);
            }
            updateState();
        }
        if (m_findAgain) {
            m_findAgain = false;
            find();
        }
    });
}

void RemoteLink::disconnectSoon()
{
    // Long enough for the release of the key that picked it to arrive.
    QTimer::singleShot(500, this, [this] {
        for (auto it = m_remotes.cbegin(); it != m_remotes.cend(); ++it) {
            if (!it.value().connected)
                continue;
            qCInfo(lcRemoteLink) << "disconnecting" << it.value().name << "as asked";
            QDBusConnection::systemBus().asyncCall(
                QDBusMessage::createMethodCall(Bluez, it.key(), Device, QStringLiteral("Disconnect")));
        }
    });
}

void RemoteLink::propertiesChanged(const QDBusMessage &message)
{
    const QList<QVariant> args = message.arguments();
    if (args.size() < 2 || args.at(0).toString() != Device)
        return;
    auto it = m_remotes.find(message.path());
    if (it == m_remotes.end())
        return;
    const QVariantMap changed = qdbus_cast<QVariantMap>(args.at(1));
    if (changed.contains(QStringLiteral("Connected"))) {
        it->connected = changed.value(QStringLiteral("Connected")).toBool();
        updateState();
    }
}

void RemoteLink::interfacesAdded(const QDBusMessage &message)
{
    // A device appearing, or a device's services appearing as it connects (newly paired remote).
    const QList<QVariant> args = message.arguments();
    if (args.size() < 2)
        return;
    const InterfaceMap interfaces = qdbus_cast<InterfaceMap>(args.at(1));
    if (interfaces.contains(Device) || interfaces.contains(QStringLiteral("org.bluez.GattService1")))
        find();
}

void RemoteLink::interfacesRemoved(const QDBusMessage &message)
{
    const QList<QVariant> args = message.arguments();
    if (args.size() < 2)
        return;
    const QString path = qdbus_cast<QDBusObjectPath>(args.at(0)).path();
    if (!m_remotes.contains(path) || !qdbus_cast<QStringList>(args.at(1)).contains(Device))
        return;
    qCInfo(lcRemoteLink) << "remote removed:" << m_remotes.value(path).name;
    QDBusConnection::systemBus().disconnect(Bluez, path, Properties, QStringLiteral("PropertiesChanged"), this,
                                            SLOT(propertiesChanged(QDBusMessage)));
    m_remotes.remove(path);
    updateState();
}

void RemoteLink::updateState()
{
    const bool paired = !m_remotes.isEmpty();
    bool connected = false;
    bool connectedMustLetGo = false;
    bool anyMustLetGo = false;
    for (const Remote &remote : std::as_const(m_remotes)) {
        anyMustLetGo = anyMustLetGo || remote.mustLetGo;
        if (remote.connected) {
            connected = true;
            connectedMustLetGo = connectedMustLetGo || remote.mustLetGo;
        }
    }
    // When a remote is connected, its own wake rules govern sleep; when none is connected,
    // keep mustLetGo true if any paired remote can wake on movement.
    const bool mustLetGo = connected ? connectedMustLetGo : anyMustLetGo;

    const bool pairedOrRuleChanged = (paired != m_paired || mustLetGo != m_mustLetGo);
    const bool connectionChanged = (connected != m_connected);
    m_paired = paired;
    m_mustLetGo = mustLetGo;
    m_connected = connected;
    if (pairedOrRuleChanged)
        emit pairedChanged();
    if (connectionChanged) {
        qCInfo(lcRemoteLink) << (connected ? "remote connected" : "remote let go");
        emit connectedChanged();
    }
}
