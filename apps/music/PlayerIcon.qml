import QtQuick
import QtQuick.Shapes
import TvShared.Ui

// The player's icons, drawn: "play", "pause", "previous", "next", "queue", "lyrics". Square;
// size it by width.
Item {
    id: icon

    property string name
    property color color: Theme.text

    implicitWidth: 40
    implicitHeight: width

    readonly property real w: width
    readonly property real h: height

    // Play: a triangle. Previous and next: a smaller one with a bar.
    Shape {
        anchors.fill: parent
        visible: icon.name === "play" || icon.name === "previous" || icon.name === "next"
        preferredRendererType: Shape.CurveRenderer
        transform: Scale { origin.x: icon.w / 2; xScale: icon.name === "previous" ? -1 : 1 }

        ShapePath {
            id: triangle

            readonly property real right: icon.name === "play" ? 0.92 : 0.74

            strokeColor: "transparent"
            fillColor: icon.color
            startX: icon.w * 0.18; startY: icon.h * 0.1
            PathLine { x: icon.w * triangle.right; y: icon.h * 0.5 }
            PathLine { x: icon.w * 0.18; y: icon.h * 0.9 }
            PathLine { x: icon.w * 0.18; y: icon.h * 0.1 }
        }
    }

    Rectangle {
        visible: icon.name === "previous" || icon.name === "next"
        x: icon.name === "next" ? icon.w * 0.76 : icon.w * 0.12
        y: icon.h * 0.12
        width: icon.w * 0.12
        height: icon.h * 0.76
        radius: 2
        color: icon.color
    }

    Repeater {
        model: icon.name === "pause" ? [0.22, 0.58] : []

        delegate: Rectangle {
            required property real modelData

            x: icon.w * modelData
            y: icon.h * 0.12
            width: icon.w * 0.2
            height: icon.h * 0.76
            radius: 2
            color: icon.color
        }
    }

    // The queue: three lines, the last one shorter.
    Repeater {
        model: icon.name === "queue" ? [0.2, 0.45, 0.7] : []

        delegate: Rectangle {
            required property real modelData
            required property int index

            x: icon.w * 0.12
            y: icon.h * modelData
            width: icon.w * (index === 2 ? 0.5 : 0.76)
            height: icon.h * 0.1
            radius: 2
            color: icon.color
        }
    }

    // Lyrics: a speech bubble with two lines of text in it.
    Rectangle {
        visible: icon.name === "lyrics"
        x: icon.w * 0.08
        y: icon.h * 0.12
        width: icon.w * 0.84
        height: icon.h * 0.6
        radius: icon.w * 0.12
        color: "transparent"
        border.color: icon.color
        border.width: Math.max(2, icon.w * 0.08)

        Repeater {
            model: [0.3, 0.55]

            delegate: Rectangle {
                required property real modelData
                required property int index

                x: parent.width * 0.2
                y: parent.height * modelData
                width: parent.width * (index === 0 ? 0.6 : 0.4)
                height: Math.max(2, icon.h * 0.07)
                radius: 1
                color: icon.color
            }
        }
    }

    Shape {
        anchors.fill: parent
        visible: icon.name === "lyrics"
        preferredRendererType: Shape.CurveRenderer

        // The bubble's tail.
        ShapePath {
            strokeColor: "transparent"
            fillColor: icon.color
            startX: icon.w * 0.28; startY: icon.h * 0.68
            PathLine { x: icon.w * 0.24; y: icon.h * 0.92 }
            PathLine { x: icon.w * 0.48; y: icon.h * 0.68 }
            PathLine { x: icon.w * 0.28; y: icon.h * 0.68 }
        }
    }
}
