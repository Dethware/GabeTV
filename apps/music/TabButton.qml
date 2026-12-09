import QtQuick

// A tab at the top of the library, as the shell's top bar draws its places. Focus: white
// fill. Selected (the tab whose grid shows): blue underline. Both can apply at once.
Rectangle {
    id: button

    property string text
    property bool selected

    signal activated()

    implicitWidth: label.implicitWidth + 64
    width: implicitWidth
    height: 72
    radius: 8
    color: activeFocus ? "white" : "transparent"

    Keys.onReturnPressed: activated()
    Keys.onEnterPressed: activated()

    Text {
        id: label

        anchors.centerIn: parent
        width: Math.min(implicitWidth, button.width - 64)
        elide: Text.ElideRight
        color: button.activeFocus ? "#101418" : button.selected ? "white" : "#90a4ae"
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
        color: "#4fc3f7"
        visible: button.selected
    }
}
