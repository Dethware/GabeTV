pragma ComponentBehavior: Bound

import QtQuick
import QtQuick.Effects
import TvShared.Ui

// A tile on Home, in the same 2:3 frame as the game covers:
// - "logo": a transparent mark centered on a lighter square, with the name under it.
// - "cover": a square picture filling that top square (Switch game icon, visualizer), with
//   the name under it.
// - "portrait": a full-bleed 2:3 cover (Steam game), with a "Paused" label when running.
Item {
    id: tile

    required property string name
    required property url icon
    property string iconStyle: "logo"
    // The app is loaded (or the Steam game is running behind the shell).
    property bool running: false

    readonly property bool isPortrait: iconStyle === "portrait"
    readonly property bool isCover: iconStyle === "cover"
    readonly property bool hasIcon: icon.toString() !== ""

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

        // Portrait cover (Steam game on Home).
        Image {
            id: portraitImage

            anchors.fill: parent
            anchors.margins: frame.border.width
            visible: tile.isPortrait
            source: tile.isPortrait ? tile.icon : ""
            sourceSize.width: Math.round(400 * Screen.devicePixelRatio)
            sourceSize.height: Math.round(600 * Screen.devicePixelRatio)
            fillMode: Image.PreserveAspectCrop
            asynchronous: true
        }

        Text {
            anchors.fill: parent
            anchors.margins: 16
            visible: tile.isPortrait && portraitImage.status !== Image.Ready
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
            width: pausedLabel.implicitWidth + 32
            height: pausedLabel.implicitHeight + 16
            radius: 8
            visible: tile.isPortrait && tile.running
            color: "#e0101418"

            Text {
                id: pausedLabel

                anchors.centerIn: parent
                color: "white"
                font.pixelSize: 26
                text: qsTr("Paused")
            }
        }

        // The square across the top of an app tile (inside the focus border). A logo sits
        // centered on this lighter square; a square cover fills it.
        Rectangle {
            id: square

            visible: !tile.isPortrait
            x: frame.border.width
            y: frame.border.width
            width: frame.width - 2 * frame.border.width
            height: width
            radius: Math.max(0, frame.radius - frame.border.width / 2)
            color: "#2b363f"

            Image {
                anchors.centerIn: parent
                visible: !tile.isCover && tile.hasIcon
                // Of the tile, not of the square, so the logo keeps its size under the focus.
                width: frame.width * 0.72
                height: width
                source: !tile.isPortrait && !tile.isCover ? tile.icon : ""
                sourceSize: Qt.size(width, height)
                fillMode: Image.PreserveAspectFit
                smooth: true
            }
        }

        // A square cover picture ("cover"), its corners rounded like the square's.
        Image {
            id: coverImage

            anchors.fill: square
            visible: tile.isCover && tile.hasIcon
            source: tile.isCover ? tile.icon : ""
            fillMode: Image.PreserveAspectCrop
            smooth: true
            mipmap: true
            asynchronous: true

            layer.enabled: tile.isCover && tile.hasIcon
            layer.effect: MultiEffect {
                maskEnabled: true
                maskSource: coverMask
                maskThresholdMin: 0.5
                maskSpreadAtMin: 1.0
            }
        }

        Item {
            id: coverMask

            width: coverImage.width
            height: coverImage.height
            visible: false
            layer.enabled: true

            Rectangle {
                anchors.fill: parent
                radius: square.radius
            }
        }

        Text {
            visible: !tile.isPortrait
            anchors.fill: parent
            anchors.margins: 16
            // Under the square as it is without the focus, so the name doesn't move with it.
            anchors.topMargin: frame.width + 16
            color: "white"
            font.pixelSize: 36
            font.weight: Font.DemiBold
            horizontalAlignment: Text.AlignHCenter
            verticalAlignment: Text.AlignVCenter
            wrapMode: Text.Wrap
            text: tile.name
        }

        // Loaded and waiting: a dot in the corner, over the picture too.
        Rectangle {
            anchors.top: parent.top
            anchors.right: parent.right
            anchors.margins: 24
            width: 20
            height: 20
            radius: 10
            color: Theme.accent
            border.color: Theme.surface
            border.width: 3
            visible: !tile.isPortrait && tile.running
        }
    }
}
