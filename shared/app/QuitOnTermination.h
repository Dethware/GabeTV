#pragma once

class QCoreApplication;

// systemd stops a unit with SIGTERM: make it (and SIGINT) a normal quit of the event loop, so
// the program cleans up on the way out. It is needed, not only nice: SDL, which GamepadInput
// uses, catches SIGTERM itself and turns it into an SDL quit event nobody reads, and the
// program would never end. Call it after the application exists.
void quitOnTermination(QCoreApplication &app);
