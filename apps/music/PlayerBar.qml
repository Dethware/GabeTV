pragma ComponentBehavior: Bound

import QtQuick
import TvShared.Ui
import "Format.js" as Format

// The player bar along the bottom of every page (DEVELOPMENT.md, The pages): what plays and
// the controls, the only ones in the player. Two rows for the keys:
//
// - Where it is: the time so far, a line, the length. With the keys, Left and Right seek,
//   ten seconds a press, faster while held, and OK toggles play/pause; the line shows its
//   knob and nothing moves.
// - The buttons: what plays (OK opens Now playing), previous, play/pause, next, lyrics and
//   the queue (Now playing on Lyrics, on Up next).
//
// Up from the buttons goes to the line, Up from the line back to the page (leaveUp()); Down
// from the buttons wraps around to the top of the page (leaveDown()) on a fresh press.
FocusScope {
    id: bar

    required property NavidromeClient client
    required property Player player

    signal leaveUp()
    signal leaveDown()
    signal nowPlayingChosen(string tab)

    readonly property var track: player.current
    readonly property bool hasTrack: track.id !== undefined

    // Into the bar from the page: the buttons, where it was last.
    function enter() {
        buttons.forceActiveFocus()
    }

    implicitHeight: 176

    Rectangle {
        anchors.fill: parent
        color: Theme.surface
    }

    // Where it is.
    FocusScope {
        id: seekRow

        anchors.left: parent.left
        anchors.right: parent.right
        anchors.top: parent.top
        height: 48

        // Seconds per press: more the longer Left or Right is held.
        property int repeats: 0

        function step(direction, event) {
            repeats = event.isAutoRepeat ? repeats + 1 : 0
            const seconds = repeats > 20 ? 60 : repeats > 6 ? 30 : 10
            bar.player.seekBy(direction * seconds * 1000)
        }

        Keys.onLeftPressed: event => step(-1, event)
        Keys.onRightPressed: event => step(1, event)
        Keys.onReturnPressed: event => { if (!event.isAutoRepeat) bar.player.togglePlay() }
        Keys.onEnterPressed: event => { if (!event.isAutoRepeat) bar.player.togglePlay() }
        Keys.onUpPressed: bar.leaveUp()
        Keys.onDownPressed: buttons.forceActiveFocus()

        // The times at both ends, always there; with the keys, white.
        Text {
            id: elapsed

            anchors.left: parent.left
            anchors.leftMargin: Theme.margin
            anchors.verticalCenter: parent.verticalCenter
            width: 140
            color: seekRow.activeFocus ? Theme.text : Theme.muted
            font.pixelSize: 26
            text: Format.time(bar.player.position)
        }

        Text {
            id: total

            anchors.right: parent.right
            anchors.rightMargin: Theme.margin
            anchors.verticalCenter: parent.verticalCenter
            width: 140
            horizontalAlignment: Text.AlignRight
            color: seekRow.activeFocus ? Theme.text : Theme.muted
            font.pixelSize: 26
            text: Format.time(bar.player.duration)
        }

        // The line between them; the same with the keys or without, but for its knob.
        Item {
            id: line

            anchors.left: elapsed.right
            anchors.right: total.left
            anchors.verticalCenter: parent.verticalCenter
            height: 8

            readonly property real done: bar.player.duration > 0
                                         ? Math.min(1, bar.player.position / bar.player.duration) : 0

            Rectangle {
                anchors.fill: parent
                radius: height / 2
                color: Theme.dim
            }

            Rectangle {
                width: parent.width * line.done
                height: parent.height
                radius: height / 2
                color: Theme.accent
            }

            // The knob, while it has the keys.
            Rectangle {
                visible: seekRow.activeFocus
                x: parent.width * line.done - width / 2
                anchors.verticalCenter: parent.verticalCenter
                width: 32
                height: 32
                radius: 16
                color: Theme.focus
            }
        }
    }

    // The buttons.
    FocusScope {
        id: buttons

        anchors.left: parent.left
        anchors.right: parent.right
        anchors.top: seekRow.bottom
        anchors.bottom: parent.bottom

        Keys.onUpPressed: seekRow.forceActiveFocus()
        // Down past the bottom edge wraps to the top of the page, only on a fresh press.
        Keys.onDownPressed: event => {
            if (!event.isAutoRepeat)
                bar.leaveDown()
        }

        // What plays: the cover and the track. OK opens Now playing.
        Rectangle {
            id: info

            anchors.left: parent.left
            anchors.leftMargin: 32
            anchors.verticalCenter: parent.verticalCenter
            width: 620
            height: 112
            radius: Theme.radius
            color: activeFocus ? Theme.focus : "transparent"
            visible: bar.hasTrack

            KeyNavigation.right: previous
            Keys.onReturnPressed: event => { if (!event.isAutoRepeat) bar.nowPlayingChosen("") }
            Keys.onEnterPressed: event => { if (!event.isAutoRepeat) bar.nowPlayingChosen("") }

            CoverArt {
                id: cover

                anchors.left: parent.left
                anchors.leftMargin: 12
                anchors.verticalCenter: parent.verticalCenter
                width: 88
                height: 88
                size: 120
                client: bar.client
                coverArt: bar.track.coverArt || ""
                title: bar.track.album || ""
            }

            Column {
                anchors.left: cover.right
                anchors.leftMargin: 20
                anchors.right: parent.right
                anchors.rightMargin: 16
                anchors.verticalCenter: parent.verticalCenter
                spacing: 4

                Text {
                    width: parent.width
                    color: info.activeFocus ? Theme.textOnFocus : Theme.text
                    font.pixelSize: 30
                    font.weight: Font.DemiBold
                    elide: Text.ElideRight
                    text: bar.track.title || ""
                }

                Text {
                    width: parent.width
                    color: info.activeFocus ? Theme.mutedOnFocus : Theme.muted
                    font.pixelSize: 24
                    elide: Text.ElideRight
                    text: [bar.track.artist, bar.track.album].filter(part => !!part).join("  ·  ")
                }
            }
        }

        Row {
            anchors.centerIn: parent
            spacing: 24

            RoundButton {
                id: previous

                anchors.verticalCenter: parent.verticalCenter
                icon: "previous"
                KeyNavigation.left: bar.hasTrack ? info : null
                KeyNavigation.right: playPause
                onActivated: bar.player.previous()
            }

            RoundButton {
                id: playPause

                anchors.verticalCenter: parent.verticalCenter
                icon: bar.player.playing ? "pause" : "play"
                size: 104
                focus: true
                KeyNavigation.right: next
                onActivated: bar.player.togglePlay()
            }

            RoundButton {
                id: next

                anchors.verticalCenter: parent.verticalCenter
                icon: "next"
                KeyNavigation.right: lyricsButton
                onActivated: bar.player.next()
            }
        }

        // Now playing on Lyrics, or on Up next.
        Row {
            anchors.right: parent.right
            anchors.rightMargin: 32
            anchors.verticalCenter: parent.verticalCenter
            spacing: 16

            RoundButton {
                id: lyricsButton

                anchors.verticalCenter: parent.verticalCenter
                icon: "lyrics"
                KeyNavigation.left: next
                KeyNavigation.right: queueButton
                onActivated: bar.nowPlayingChosen("lyrics")
            }

            RoundButton {
                id: queueButton

                anchors.verticalCenter: parent.verticalCenter
                icon: "queue"
                KeyNavigation.left: lyricsButton
                onActivated: bar.nowPlayingChosen("queue")
            }
        }
    }
}
