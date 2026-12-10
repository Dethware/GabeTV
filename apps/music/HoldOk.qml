import QtQuick

// OK let go: clicked(); held for a moment: held(), and its release does nothing (the shell's
// tiles work the same way). A view hands its key events over:
//
//     Keys.onPressed: event => holdOk.press(event)
//     Keys.onReleased: event => holdOk.release(event)
//
// Other keys pass through untouched.
QtObject {
    id: hold

    signal clicked()
    signal held()

    property bool down: false
    // How long OK is held for the menu, as in the shell.
    property int interval: 600

    property Timer timer: Timer {
        interval: hold.interval
        onTriggered: hold.held()
    }

    function isOk(event) {
        return event.key === Qt.Key_Return || event.key === Qt.Key_Enter
    }

    function press(event) {
        if (!isOk(event))
            return
        event.accepted = true
        if (event.isAutoRepeat || down)
            return
        down = true
        timer.restart()
    }

    function release(event) {
        if (!isOk(event))
            return
        event.accepted = true
        if (event.isAutoRepeat || !down)
            return
        down = false
        if (timer.running) {
            timer.stop()
            clicked()
        }
    }

    // When the view loses the keys in the middle of a press.
    function cancel() {
        down = false
        timer.stop()
    }
}
