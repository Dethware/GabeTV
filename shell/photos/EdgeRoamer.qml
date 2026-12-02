import QtQuick

// Holds one of the screensaver's texts in a slot on the screen's left or right side (top,
// middle or bottom, `margin` in from the edges, nudged up or down by `shift`) and moves it to
// another when asked: it slides off towards the new slot while fading out, then slides in to
// it from the same direction while fading in. When the text changes size while it stays put,
// it glides to keep to its slot (a photo's place appearing or going keeps the date's bottom
// edge where it was in a bottom slot).
Item {
    id: roamer

    // 0 left, 1 right.
    property int side: 0
    // 0 top, 1 middle, 2 bottom.
    property int row: 2
    // How far in from the slot, in pixels: down from the top, up from the bottom, down from
    // the middle (negative is up).
    property real shift: 0
    property real margin: 64
    // How far it slides out and in.
    property real travel: 160
    property int duration: 1000
    // True while it fades out: a new text can wait until it is out of sight.
    readonly property bool leaving: phase === 1

    // The top left corner of the text in a slot.
    function at(side, row, shift) {
        const x = side === 1 ? parent.width - width - margin : margin
        const y = row === 0 ? margin + shift
                : row === 1 ? (parent.height - height) / 2 + shift
                : parent.height - height - margin - shift
        return Qt.point(x, y)
    }

    // Straight to a slot, without moving there.
    function place(side, row, shift) {
        move.stop()
        phase = 3 // no gliding there
        roamer.side = side
        roamer.row = row
        roamer.shift = shift
        dx = 0
        dy = 0
        opacity = 1
        phase = 0
    }

    function moveTo(side, row, shift) {
        if (phase !== 0)
            return
        const from = at(roamer.side, roamer.row, roamer.shift)
        const to = at(side, row, shift)
        const length = Math.hypot(to.x - from.x, to.y - from.y)
        towardsX = length > 0 ? (to.x - from.x) / length : 0
        towardsY = length > 0 ? (to.y - from.y) / length : 0
        target = { side: side, row: row, shift: shift }
        phase = 1
        move.start()
    }

    // 0 still, 1 leaving, 2 arriving, 3 being placed.
    property int phase: 0
    property var target
    property real towardsX
    property real towardsY
    // Where it slides to and from, relative to its slot.
    property real dx
    property real dy

    readonly property point base: at(side, row, shift)
    property real baseX: base.x
    property real baseY: base.y

    Behavior on baseX { enabled: roamer.phase === 0; NumberAnimation { duration: 4000; easing.type: Easing.InOutSine } }
    Behavior on baseY { enabled: roamer.phase === 0; NumberAnimation { duration: 4000; easing.type: Easing.InOutSine } }

    x: baseX + dx
    y: baseY + dy
    width: childrenRect.width
    height: childrenRect.height

    SequentialAnimation {
        id: move

        ParallelAnimation {
            NumberAnimation {
                target: roamer
                property: "dx"
                from: 0
                to: roamer.towardsX * roamer.travel
                duration: roamer.duration
                easing.type: Easing.InSine
            }
            NumberAnimation {
                target: roamer
                property: "dy"
                from: 0
                to: roamer.towardsY * roamer.travel
                duration: roamer.duration
                easing.type: Easing.InSine
            }
            NumberAnimation {
                target: roamer
                property: "opacity"
                from: 1
                to: 0
                duration: roamer.duration
                easing.type: Easing.InSine
            }
        }

        ScriptAction {
            script: {
                roamer.phase = 2
                roamer.side = roamer.target.side
                roamer.row = roamer.target.row
                roamer.shift = roamer.target.shift
            }
        }

        ParallelAnimation {
            NumberAnimation {
                target: roamer
                property: "dx"
                from: -roamer.towardsX * roamer.travel
                to: 0
                duration: roamer.duration
                easing.type: Easing.OutSine
            }
            NumberAnimation {
                target: roamer
                property: "dy"
                from: -roamer.towardsY * roamer.travel
                to: 0
                duration: roamer.duration
                easing.type: Easing.OutSine
            }
            NumberAnimation {
                target: roamer
                property: "opacity"
                from: 0
                to: 1
                duration: roamer.duration
                easing.type: Easing.OutSine
            }
        }

        ScriptAction { script: roamer.phase = 0 }
    }
}
