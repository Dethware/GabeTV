#include "WakeOnLan.h"

#include "Ssap.h"

#include <QDir>
#include <QFile>
#include <QFileInfo>
#include <QHostAddress>
#include <QLoggingCategory>
#include <QNetworkInterface>
#include <QUdpSocket>

Q_LOGGING_CATEGORY(lcWake, "tvlink.wake")

namespace {

QString storePath()
{
    return QDir::homePath() + QStringLiteral("/.config/tvlink/tv-hardware-address");
}

// "40:53:8c:03:88:cb" as six bytes; empty if it isn't one.
QByteArray parse(const QString &text)
{
    const QByteArray bytes = QByteArray::fromHex(text.trimmed().remove(QLatin1Char(':')).toLatin1());
    return bytes.size() == 6 && bytes != QByteArray(6, '\0') ? bytes : QByteArray();
}

} // namespace

WakeOnLan::WakeOnLan(QObject *parent)
    : QObject(parent)
{
    QFile file(storePath());
    if (file.open(QIODevice::ReadOnly))
        m_hardwareAddress = parse(QString::fromLatin1(file.readAll()));
}

void WakeOnLan::learn()
{
    // /proc/net/arp: "IP address  HW type  Flags  HW address  Mask  Device"; flags 0x2 is a
    // complete entry.
    QFile arp(QStringLiteral("/proc/net/arp"));
    if (!arp.open(QIODevice::ReadOnly))
        return;
    const QString tv = Ssap::address();
    for (const QByteArray &line : arp.readAll().split('\n')) {
        const QList<QByteArray> fields = line.simplified().split(' ');
        if (fields.size() < 4 || QString::fromLatin1(fields[0]) != tv || fields[2] != "0x2")
            continue;
        const QByteArray address = parse(QString::fromLatin1(fields[3]));
        if (address.isEmpty() || address == m_hardwareAddress)
            return;
        m_hardwareAddress = address;
        QDir().mkpath(QFileInfo(storePath()).path());
        QFile file(storePath());
        if (file.open(QIODevice::WriteOnly | QIODevice::Truncate))
            file.write(fields[3] + '\n');
        qCInfo(lcWake) << "the TV's hardware address is" << fields[3].constData();
        return;
    }
}

bool WakeOnLan::send()
{
    if (m_hardwareAddress.isEmpty()) {
        qCWarning(lcWake) << "can't turn the TV on: its hardware address isn't known yet"
                          << "(it is learnt the first time the TV is reachable)";
        return false;
    }
    // The machine's own address on the TV's network, and that network's broadcast.
    const QHostAddress tv(Ssap::address());
    QHostAddress local, broadcast;
    for (const QNetworkInterface &interface : QNetworkInterface::allInterfaces()) {
        for (const QNetworkAddressEntry &entry : interface.addressEntries()) {
            if (entry.ip().protocol() == QAbstractSocket::IPv4Protocol
                && tv.isInSubnet(entry.ip(), entry.prefixLength())) {
                local = entry.ip();
                broadcast = entry.broadcast();
            }
        }
    }
    if (local.isNull() || broadcast.isNull()) {
        qCWarning(lcWake) << "can't turn the TV on: no address on its network (is the cable set up?)";
        return false;
    }

    QByteArray packet(6, char(0xff));
    for (int i = 0; i < 16; ++i)
        packet += m_hardwareAddress;
    QUdpSocket socket;
    if (!socket.bind(local)) {
        qCWarning(lcWake) << "can't send from" << local.toString() << "-" << socket.errorString();
        return false;
    }
    // Port 9 (discard) is the usual one; 7 (echo) is also listened to by some.
    const bool sent = socket.writeDatagram(packet, broadcast, 9) == packet.size()
                      && socket.writeDatagram(packet, broadcast, 7) == packet.size();
    if (sent)
        qCInfo(lcWake) << "sent the TV its wake-up to" << broadcast.toString();
    else
        qCWarning(lcWake) << "couldn't send the TV its wake-up to" << broadcast.toString() << "-" << socket.errorString();
    return sent;
}
