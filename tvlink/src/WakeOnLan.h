#pragma once

#include <QByteArray>
#include <QObject>

// Turns the TV on over the cable: the magic packet (six 0xff, then the hardware address
// sixteen times) as a broadcast on the cable's network, UDP ports 9 and 7. Measured: the TV
// is back about a second later. Needs the TV's "Turn on via Wi-Fi" on (it covers the
// cable too).
//
// The hardware address is learnt from the machine's neighbour table while the TV is
// reachable, and kept in ~/.config/tvlink/tv-hardware-address, since a TV in standby
// can't be asked for it.
class WakeOnLan : public QObject
{
    Q_OBJECT

public:
    explicit WakeOnLan(QObject *parent = nullptr);

    // Call while the TV answers.
    void learn();
    // False when the hardware address isn't known yet, or there's no address on the cable.
    bool send();

private:
    QByteArray m_hardwareAddress;
};
