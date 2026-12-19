import QtQuick
import TvShared.Input
import TvShared.Ui

// A tab at the top of the library, as the shell's top bar draws its places. Focus: white
// fill. Selected (the tab whose grid shows): blue underline. Both can apply at once.
Rectangle {
    id: button

    Nav.target: true

    property string text
    property bool selected

    signal activated()

    implicitWidth: label.implicitWidth + 64
    width: implicitWidth
    height: 72
    radius: 8
    color: activeFocus ? Theme.focus : "transparent"

    Keys.onReturnPressed: activated()
    Keys.onEnterPressed: activated()

    Text {
        id: label

        anchors.centerIn: parent
        width: Math.min(implicitWidth, button.width - 64)
        elide: Text.ElideRight
        color: button.activeFocus ? Theme.textOnFocus : button.selected ? Theme.text : Theme.muted
        font.pixelSize: 36
        font.bold: button.selected
        text: button.text
    }

    Rectangle {
        anchors.horizontalCenter: parent.horizontalCenter
        anchors.bottom: parent.bottom
        anchors.bottomMargin: -10
        width: label.width
        height: 6
        radius: 3
        color: Theme.accent
        visible: button.selected
    }
}
