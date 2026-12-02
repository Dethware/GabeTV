import QtQuick

// The time of day, "14:05". It checks the clock every second, so it is right at once after
// a sleep too (timers don't count the time asleep).
Text {
    id: clock

    property bool running: visible

    function update() {
        const now = Qt.formatTime(new Date(), "hh:mm")
        if (text !== now)
            text = now
    }

    Component.onCompleted: update()

    Timer {
        interval: 1000
        repeat: true
        running: clock.running
        triggeredOnStart: true
        onTriggered: clock.update()
    }
}
