import QtQuick
import TvShared.Input
import TvShared.Ui

// A round button with a drawn icon (PlayerIcon), in the player bar. Focus: white fill.
Rectangle {
    id: button

    Nav.target: true

    property string icon
    property int size: 88

    signal activated()

    width: size
    height: size
    radius: size / 2
    color: activeFocus ? Theme.focus : "transparent"

    Keys.onReturnPressed: event => { if (!event.isAutoRepeat) activated() }
    Keys.onEnterPressed: event => { if (!event.isAutoRepeat) activated() }

    PlayerIcon {
        anchors.centerIn: parent
        width: button.size * 0.42
        name: button.icon
        color: button.activeFocus ? Theme.textOnFocus : Theme.text
    }
}
