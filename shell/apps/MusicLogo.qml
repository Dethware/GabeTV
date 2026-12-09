import QtQuick

// The music player's mark: two beamed notes, in the shell's blue. Drawn, so it scales cleanly
// and needs no image file. Size it by width; it is square.
Item {
    id: logo

    implicitWidth: 160
    implicitHeight: width

    readonly property color ink: "#4fc3f7"

    // The beam, rising to the right.
    Rectangle {
        x: logo.width * 0.34
        y: logo.height * 0.12
        width: logo.width * 0.56
        height: logo.height * 0.12
        color: logo.ink
        transform: Rotation { origin.x: 0; origin.y: 0; angle: -10 }
    }

    // The stems.
    Rectangle {
        x: logo.width * 0.34
        y: logo.height * 0.15
        width: logo.width * 0.06
        height: logo.height * 0.6
        color: logo.ink
    }

    Rectangle {
        x: logo.width * 0.84
        y: logo.height * 0.06
        width: logo.width * 0.06
        height: logo.height * 0.6
        color: logo.ink
    }

    // The heads, tilted.
    Rectangle {
        x: logo.width * 0.12
        y: logo.height * 0.66
        width: logo.width * 0.28
        height: logo.height * 0.2
        radius: height / 2
        rotation: -20
        color: logo.ink
    }

    Rectangle {
        x: logo.width * 0.62
        y: logo.height * 0.57
        width: logo.width * 0.28
        height: logo.height * 0.2
        radius: height / 2
        rotation: -20
        color: logo.ink
    }
}
