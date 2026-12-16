#pragma once

#include <QString>

// Inside Steam's Gaming Mode only X11 windows can be shown on screen. Forces the xcb
// platform plugin when GAMESCOPE_WAYLAND_DISPLAY is set and QT_QPA_PLATFORM is not.
// Call before QGuiApplication is constructed.
void useX11InGamescope();

// Reads the X screen's height in pixels (gamescope's output resolution), or 0 if X cannot
// be queried.
int screenHeight();

// Scales a program's whole interface to the screen: sizes in its QML are for a screen
// `designHeight` pixels high, and Qt's scale factor becomes (screenHeight / designHeight)
// multiplied by the user's configured scale in ~/.config/tvshell/tvshell.conf ([display]
// scale, or [display] <appId>Scale if set). It has to run before the application object
// exists; an explicit QT_SCALE_FACTOR wins. Returns the screen's height (0 if X couldn't
// be asked).
//
// The factor can't change in a running program: one that must follow a change of resolution
// or scale has to be started again (the shell exits with code 75 for that).
int scaleToScreen(int designHeight, const QString &appId = {});
