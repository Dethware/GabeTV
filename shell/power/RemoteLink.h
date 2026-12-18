#pragma once

#include <QDBusMessage>
#include <QMap>
#include <QObject>
#include <QtQml/qqmlregistration.h>

// Whether the remote is connected right now, followed through bluez on the system bus
// (no root). A remote is a paired device that offers the Android TV Voice service
// (ab5e0001-…, in its Device1.UUIDs).
//
// What the idle chain needs it for: whether the remote is one that must let go (`mustLetGo`),
// and if so, whether it is connected. The Chromecast remote (18D1:9450) can wake the machine
// only if it let go of its connection by itself before the machine went to sleep, about 30
// minutes after it was last used, and it wakes the machine when merely moved; after a wake
// it connects within a fraction of a second if it was the one that woke the machine
// (../docs/gabecube-findings.md, "Two ways of going to sleep"). The Google TV Remote
// (18D1:9451) wakes the machine while connected, and only with a press ("A second remote").
//
// Changes arrive as bluez's PropertiesChanged on each paired remote, so a connection is seen
// as it happens; a device paired later (InterfacesAdded) is picked up too.
class RemoteLink : public QObject
{
    Q_OBJECT
    QML_ELEMENT

    // A remote is paired.
    Q_PROPERTY(bool paired READ paired NOTIFY pairedChanged)
    Q_PROPERTY(bool connected READ connected NOTIFY connectedChanged)
    // The paired remote can wake the machine only after letting go of its connection.
    Q_PROPERTY(bool mustLetGo READ mustLetGo NOTIFY pairedChanged)

public:
    explicit RemoteLink(QObject *parent = nullptr);

    bool paired() const { return !m_remotes.isEmpty(); }
    bool connected() const { return m_connected; }
    bool mustLetGo() const { return m_mustLetGo; }

    // Ends the remote's Bluetooth connection, a moment from now: the key that asked for it
    // is let go first. The remote connects again with its next press. While a game is
    // played with Joy-Cons, the Google TV Remote's connection makes them drop
    // (../docs/gabecube-findings.md, 2026-12-11 and 2026-12-13).
    Q_INVOKABLE void disconnectSoon();

signals:
    void pairedChanged();
    void connectedChanged();

private slots:
    void propertiesChanged(const QDBusMessage &message);
    void interfacesAdded(const QDBusMessage &message);
    void interfacesRemoved(const QDBusMessage &message);

private:
    struct Remote
    {
        QString name;
        bool connected = false;
        bool mustLetGo = false;
    };

    // Looks through bluez's objects for paired remotes and reads whether they are connected.
    void find();
    void updateState();

    QMap<QString, Remote> m_remotes;
    bool m_finding = false;
    bool m_findAgain = false;
    bool m_paired = false;
    bool m_connected = false;
    bool m_mustLetGo = false;
};
