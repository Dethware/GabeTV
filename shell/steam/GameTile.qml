import QtQuick
import TvShared.Ui

Item {
    id: tile

    required property string appId
    required property string name
    required property url cover

    readonly property bool running: GridView.view.runningAppId === appId

    width: GridView.view.cellWidth
    height: GridView.view.cellHeight

    Rectangle {
        id: frame

        anchors.fill: parent
        anchors.margins: 16
        radius: Theme.radius
        color: Theme.surface
        border.color: Theme.focus
        border.width: tile.GridView.isCurrentItem && tile.GridView.view.activeFocus ? Theme.focusFrame : 0

        Image {
            id: coverImage

            anchors.fill: parent
            anchors.margins: frame.border.width
            source: tile.cover
            sourceSize.width: Math.round(400 * Screen.devicePixelRatio)
            sourceSize.height: Math.round(600 * Screen.devicePixelRatio)
            fillMode: Image.PreserveAspectCrop
            asynchronous: true
        }

        Text {
            anchors.fill: parent
            anchors.margins: 16
            visible: coverImage.status !== Image.Ready
            color: "white"
            font.pixelSize: 28
            wrapMode: Text.Wrap
            horizontalAlignment: Text.AlignHCenter
            verticalAlignment: Text.AlignVCenter
            text: tile.name
        }

        Rectangle {
            anchors.left: parent.left
            anchors.bottom: parent.bottom
            anchors.margins: 24
            width: runningLabel.implicitWidth + 32
            height: runningLabel.implicitHeight + 16
            radius: 8
            visible: tile.running
            color: "#e0101418"

            Text {
                id: runningLabel

                anchors.centerIn: parent
                color: "white"
                font.pixelSize: 26
                text: qsTr("Paused")
            }
        }
    }
}
