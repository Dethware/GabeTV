import QtQuick
import TvShared.Ui

// What's playing in the background, in the top bar: the app's icon, a state mark (three
// bars: playing, two: paused) and the title. Focus: white fill, like the other bar buttons.
// OK toggles pause.
Rectangle {
    id: button

    property url icon
    property string title
    property string artist
    property bool paused

    readonly property color ink: activeFocus ? Theme.textOnFocus : "#cfd8dc"

    width: row.implicitWidth + 64
    height: 72
    radius: Theme.radius
    color: activeFocus ? Theme.focus : Theme.surface

    Accessible.role: Accessible.Button
    Accessible.name: (paused ? qsTr("Paused: %1") : qsTr("Playing: %1")).arg(title)

    Row {
        id: row

        anchors.left: parent.left
        anchors.leftMargin: 32
        anchors.verticalCenter: parent.verticalCenter
        spacing: 20

        Image {
            anchors.verticalCenter: parent.verticalCenter
            visible: button.icon.toString() !== ""
            width: 48
            height: 48
            source: button.icon
            sourceSize: Qt.size(width, height)
            fillMode: Image.PreserveAspectFit
            smooth: true
        }

        // Playing: three bars of different heights. Paused: two equal ones.
        Row {
            anchors.verticalCenter: parent.verticalCenter
            spacing: 6

            Repeater {
                model: button.paused ? [28, 28] : [16, 28, 20]

                delegate: Rectangle {
                    required property int modelData

                    anchors.bottom: parent.bottom
                    width: button.paused ? 8 : 6
                    height: modelData
                    radius: 2
                    color: button.ink
                }
            }
        }

        Text {
            anchors.verticalCenter: parent.verticalCenter
            // A fixed limit: sizing it from the button, which is sized from this row, loops.
            width: Math.min(implicitWidth, 1100)
            elide: Text.ElideRight
            color: button.ink
            font.pixelSize: 30
            text: button.artist.length > 0 ? button.title + "  ·  " + button.artist : button.title
        }
    }
}
