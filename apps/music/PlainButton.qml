import QtQuick
import TvShared.Input
import TvShared.Ui

// A button on a page: Play, Shuffle. Focus: white fill.
Rectangle {
    id: button

    Nav.target: true

    property string text

    signal activated()

    width: Math.max(220, label.implicitWidth + 64)
    height: 80
    radius: 40
    color: activeFocus ? Theme.focus : Theme.surface

    Keys.onReturnPressed: activated()
    Keys.onEnterPressed: activated()

    Text {
        id: label

        anchors.centerIn: parent
        color: button.activeFocus ? Theme.textOnFocus : Theme.text
        font.pixelSize: 32
        font.weight: Font.DemiBold
        text: button.text
    }
}
