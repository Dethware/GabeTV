#pragma once

#include <QObject>
#include <QtQml/qqmlregistration.h>

class QDBusPendingCallWatcher;

// What the menu (MenuDialog) does for power: power off or restart the machine (logind, allowed
// for the active session without root) and switch off controllers. Sleep goes through the idle chain
// (IdleController::sleep), which waits for the remote to let go first.
//
// Controllers:
// - Steam Controllers on a wireless puck (28de:1304 / 28de:1305): the classic Steam Controller
//   "turn off" feature report (0x9F "off!") on each of the puck's HID interfaces, through
//   hidraw. `deck` may open those (uaccess ACL), alongside Steam. Interfaces without a
//   controller refuse it (EPIPE).
// - Bluetooth gamepads: disconnected through bluez, which makes most of them switch off.
//   The remote (a Bluetooth keyboard) is left alone.
class PowerActions : public QObject
{
    Q_OBJECT
    QML_ELEMENT

public:
    explicit PowerActions(QObject *parent = nullptr);

    Q_INVOKABLE void powerOff();
    Q_INVOKABLE void restart();
    // Switches off connected controllers; controllersTurnedOff() reports how many were told.
    Q_INVOKABLE void turnOffControllers();

signals:
    void controllersTurnedOff(int count);

private:
    int turnOffSteamControllers();
    void turnOffBluetoothControllers();
    void onBluetoothObjects(QDBusPendingCallWatcher *finished);

    bool m_turningOff = false;
    int m_steamCount = 0;
};
