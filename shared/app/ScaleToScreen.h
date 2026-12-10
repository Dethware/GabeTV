#pragma once

// Scales a program's whole interface to the screen: sizes in its QML are for a screen
// `designHeight` pixels high, and Qt's scale factor becomes the X screen's height (gamescope's
// output resolution) divided by that. It has to run before the application object exists; an
// explicit QT_SCALE_FACTOR wins. Returns the screen's height (0 if X couldn't be asked).
//
// The factor can't change in a running program: one that must follow a change of resolution
// has to be started again (the shell exits for that, ../../shell/DEVELOPMENT.md).
int scaleToScreen(int designHeight);
