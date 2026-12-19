#include "Bluetooth.h"
#include "ControllerService.h"
#include "DeviceWatcher.h"
#include "EmulatorServer.h"
#include "MotionCalibration.h"
#include "MotionServer.h"
#include "UnitManager.h"

#include <QCoreApplication>
#include <QLoggingCategory>

Q_LOGGING_CATEGORY(lcMain, "tvcontrollers")

// The TV's controller service: the only program that talks to the Joy-Cons. See
// DEVELOPMENT.md for how the parts fit.
int main(int argc, char *argv[])
{
    QCoreApplication app(argc, argv);
    QCoreApplication::setApplicationName(QStringLiteral("tvcontrollers"));

    DeviceWatcher watcher;
    UnitManager units(&watcher);
    Bluetooth bluetooth;
    MotionCalibration calibration(&watcher);
    ControllerService service(&watcher, &units, &bluetooth, &calibration);
    MotionServer motion(&units);
    EmulatorServer emulators(&watcher, &units);
    // While an emulator has a game being played, the controllers are the game's alone.
    QObject::connect(&emulators, &EmulatorServer::playingChanged, &units, &UnitManager::setPadsHeld);
    // A switched-off Joy-Con leaves a dead connection that the machine keeps for 20 s, and
    // until it is gone a button press can't reconnect. Drop it at once.
    QObject::connect(&watcher, &DeviceWatcher::joyConSwitchedOff, &bluetooth, &Bluetooth::switchOff);
    QObject::connect(&watcher, &DeviceWatcher::joyConAdded, &bluetooth, [&bluetooth](JoyCon *joyCon) {
        bluetooth.follow(joyCon->address());
        // Rumble needs the connection kept active (JoyCon::setRumbleWanted). The emulator
        // server hears of a Joy-Con first and may already want it, so the state as it is
        // now counts too.
        QObject::connect(joyCon, &JoyCon::activeLinkWanted, &bluetooth,
                         [&bluetooth, joyCon](bool wanted) { bluetooth.setSniffAllowed(joyCon->address(), !wanted); });
        if (joyCon->wantsActiveLink())
            bluetooth.setSniffAllowed(joyCon->address(), false);
        // A Joy-Con only charges on its stand, never in play (a Pro Controller may be
        // played while plugged in, so JoyCon only emits this for left and right Joy-Cons).
        QObject::connect(joyCon, &JoyCon::startedCharging, &bluetooth,
                         [&bluetooth, joyCon] { bluetooth.switchOff(joyCon->address()); });
    });

    qCInfo(lcMain) << "started";
    return app.exec();
}
