pragma ComponentBehavior: Bound

import QtQuick
import QtQuick.Effects

// An app in a place's grid, in the same frame as the game covers: a square across the top of
// the tile with the name under it. In the square is the app's logo, or a picture of its
// own that fills it (a Switch game's icon, the visualizer's screenshot).
Item {
    id: tile

    required property string appId
    required property string name
    // The app's logo, as AppLogo names it.
    required property string logo
    // A square picture in place of a logo; used when set.
    property url icon
    // The app is loaded: a mark in the tile's corner.
    property bool running: false

    readonly property bool hasIcon: icon.toString() !== ""

    width: GridView.view.cellWidth
    height: GridView.view.cellHeight

    Rectangle {
        id: frame

        anchors.fill: parent
        anchors.margins: 16
        radius: 8
        color: "#1d252c"
        border.color: "white"
        border.width: tile.GridView.isCurrentItem && tile.GridView.view.activeFocus ? 6 : 0

        // The square the picture fills, across the top of the tile (inside the focus border, like
        // a cover). A logo doesn't fill it, so the square is a shade brighter than the tile: that
        // keeps it a square, and the tiles alike.
        Rectangle {
            id: square

            x: frame.border.width
            y: frame.border.width
            width: frame.width - 2 * frame.border.width
            height: width
            radius: Math.max(0, frame.radius - frame.border.width / 2)
            color: "#2b363f"

            AppLogo {
                anchors.centerIn: parent
                // Of the tile, not of the square, so the logo keeps its size under the focus.
                width: frame.width * 0.6 * optical
                height: width
                app: tile.hasIcon ? "" : tile.logo
            }
        }

        // The picture, its corners rounded like the square's.
        Image {
            id: iconImage

            anchors.fill: square
            visible: tile.hasIcon
            source: tile.icon
            fillMode: Image.PreserveAspectCrop
            smooth: true
            mipmap: true
            asynchronous: true

            layer.enabled: tile.hasIcon
            layer.effect: MultiEffect {
                maskEnabled: true
                maskSource: iconMask
                maskThresholdMin: 0.5
                maskSpreadAtMin: 1.0
            }
        }

        Item {
            id: iconMask

            width: iconImage.width
            height: iconImage.height
            visible: false
            layer.enabled: true

            Rectangle {
                anchors.fill: parent
                radius: square.radius
            }
        }

        Text {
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
            color: "#4fc3f7"
            border.color: "#1d252c"
            border.width: 3
            visible: tile.running
        }
    }
}
