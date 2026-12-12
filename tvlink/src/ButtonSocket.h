#pragma once

#include <QObject>
#include <QStringList>
#include <QTimer>
#include <QWebSocket>

class Ssap;

// The TV remote's buttons, pressed from the machine: a second WebSocket at a path the TV
// gives out per session, text frames "type:button\nname:VOLUMEUP\n\n". Names as aiowebostv
// lists them (UP, DOWN, LEFT, RIGHT, ENTER, BACK, HOME, MENU, VOLUMEUP, MUTE, 0 to 9, ...).
// They reach the TV's own menus too.
//
// Opened at the first press and kept until the TV connection ends. Presses go out a fifth
// of a second apart, so that a sequence (a menu code) arrives as separate presses.
class ButtonSocket : public QObject
{
    Q_OBJECT

public:
    explicit ButtonSocket(Ssap *ssap, QObject *parent = nullptr);

    void press(const QString &name);

private:
    void open();
    void sendNext();

    Ssap *m_ssap;
    QWebSocket m_socket;
    bool m_opening = false;
    QStringList m_queued;
    QTimer m_pace;
};
