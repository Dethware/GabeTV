#pragma once

#include <QStringList>

// "tvlink <command>" from a shell: calls the running service on the session bus, so the
// one connection to the TV is shared. "tvlink help" lists the commands:
//
//   tvlink status                      Connected, Power, Volume, Muted, App
//   tvlink on | off | screen on|off
//   tvlink volume 20 | mute on|off | input HDMI_3 | button HOME | toast "text"
//   tvlink settings picture backlight pictureMode
//   tvlink set picture backlight 28
//   tvlink request ssap://audio/getVolume ['{...}']
//   tvlink pair                        the TV shows its prompt; accept it with its remote
int runClient(const QStringList &arguments);
