pragma ComponentBehavior: Bound

import QtQuick
import "Format.js" as Format

// What plays: the cover, the track and where it is at the left; its lyrics at the right, the
// sung line in the middle, in white; the queue along the bottom.
//
// OK plays and pauses, Left and Right go to the track before and after, Down goes into the
// queue. There Left and Right move along it, OK plays the chosen track, Up comes back.
FocusScope {
    id: page

    required property NavidromeClient client
    required property Player player

    readonly property var track: player.current
    readonly property var lyrics: player.lyrics

    // The controls: the page itself, with nothing drawn for them but the hints.
    Item {
        id: controls

        anchors.fill: parent
        focus: true

        Keys.onReturnPressed: page.player.togglePlay()
        Keys.onEnterPressed: page.player.togglePlay()
        Keys.onLeftPressed: page.player.previous()
        Keys.onRightPressed: page.player.next()
        Keys.onDownPressed: {
            if (queue.count > 0)
                queue.forceActiveFocus()
        }
    }

    Column {
        id: side

        x: 96
        y: 64
        width: 440
        spacing: 12

        Rectangle {
            width: parent.width
            height: width
            radius: 8
            color: "#1d252c"

            Image {
                anchors.fill: parent
                source: page.client.coverUrl(page.track.coverArt || "", 600)
                sourceSize.width: 600
                sourceSize.height: 600
                fillMode: Image.PreserveAspectCrop
                asynchronous: true
                smooth: true
            }
        }

        Text {
            width: parent.width
            color: "white"
            font.pixelSize: 40
            font.weight: Font.DemiBold
            elide: Text.ElideRight
            text: page.track.title || qsTr("Nothing plays")
        }

        Text {
            width: parent.width
            color: "white"
            font.pixelSize: 30
            elide: Text.ElideRight
            text: page.track.artist || ""
        }

        Text {
            width: parent.width
            color: "#90a4ae"
            font.pixelSize: 26
            elide: Text.ElideRight
            text: page.track.album || ""
        }

        // Where it is.
        Item {
            width: parent.width
            height: 56

            Rectangle {
                id: bar

                anchors.left: parent.left
                anchors.right: parent.right
                anchors.top: parent.top
                anchors.topMargin: 12
                height: 8
                radius: 4
                color: "#37474f"

                Rectangle {
                    width: page.player.duration > 0
                           ? parent.width * Math.min(1, page.player.position / page.player.duration) : 0
                    height: parent.height
                    radius: parent.radius
                    color: "#4fc3f7"
                }
            }

            Text {
                anchors.left: parent.left
                anchors.bottom: parent.bottom
                color: "#90a4ae"
                font.pixelSize: 24
                text: (page.player.playing ? "▶  " : "❚❚  ") + Format.time(page.player.position)
            }

            Text {
                anchors.right: parent.right
                anchors.bottom: parent.bottom
                color: "#90a4ae"
                font.pixelSize: 24
                text: Format.time(page.player.duration)
            }
        }
    }

    // The lyrics. Synced: the sung line in the middle, in white. Plain: they move along with
    // the track, as far through them as it is through the track, all in one colour.
    ListView {
        id: lyricsView

        anchors.left: side.right
        anchors.leftMargin: 120
        anchors.right: parent.right
        anchors.rightMargin: 96
        anchors.top: parent.top
        anchors.topMargin: 64
        anchors.bottom: queue.top
        anchors.bottomMargin: 32
        clip: true
        interactive: false
        model: page.lyrics.lines
        spacing: 12
        highlightMoveDuration: 400
        highlightMoveVelocity: -1
        preferredHighlightBegin: height / 2 - 40
        preferredHighlightEnd: height / 2 + 40
        highlightRangeMode: ListView.ApplyRange
        currentIndex: page.lyrics.synced ? page.lyrics.currentLine
                    : page.player.duration > 0 ? Math.floor(count * page.player.position / page.player.duration) : 0

        delegate: Text {
            required property var modelData
            required property int index

            width: ListView.view.width
            color: !page.lyrics.synced || index === page.lyrics.currentLine ? "white" : "#546e7a"
            font.pixelSize: 40
            font.weight: page.lyrics.synced && index === page.lyrics.currentLine ? Font.DemiBold : Font.Normal
            wrapMode: Text.Wrap
            text: modelData.text
        }
    }

    Text {
        anchors.centerIn: lyricsView
        visible: lyricsView.count === 0 && page.track.id !== undefined
        color: "#546e7a"
        font.pixelSize: 36
        text: qsTr("No lyrics")
    }

    // The queue.
    ListView {
        id: queue

        anchors.left: parent.left
        anchors.right: parent.right
        anchors.bottom: hints.top
        anchors.leftMargin: 80
        anchors.rightMargin: 80
        height: 230
        orientation: ListView.Horizontal
        clip: true
        model: page.player.queue
        highlightMoveDuration: 150
        preferredHighlightBegin: 0
        preferredHighlightEnd: width - 200
        highlightRangeMode: ListView.ApplyRange

        // While the controls have the keys, the queue shows the current track at its start.
        Binding on currentIndex {
            when: !queue.activeFocus
            value: Math.max(0, page.player.currentIndex)
            // Restoring an older value when the queue takes the keys came after the first key
            // there, and undid it.
            restoreMode: Binding.RestoreNone
        }

        Keys.onUpPressed: controls.forceActiveFocus()
        Keys.onReturnPressed: page.player.jumpTo(currentIndex)
        Keys.onEnterPressed: page.player.jumpTo(currentIndex)

        delegate: Item {
            id: entry

            required property var modelData
            required property int index

            readonly property bool highlighted: ListView.isCurrentItem && ListView.view.activeFocus
            readonly property bool current: index === page.player.currentIndex

            width: 200
            height: ListView.view.height

            Rectangle {
                id: cover

                anchors.horizontalCenter: parent.horizontalCenter
                y: 8
                width: 168
                height: 168
                radius: 8
                color: "#1d252c"
                border.color: entry.highlighted ? "white" : "#4fc3f7"
                border.width: entry.highlighted ? 6 : entry.current ? 3 : 0

                Image {
                    anchors.fill: parent
                    anchors.margins: parent.border.width
                    source: page.client.coverUrl(entry.modelData.coverArt || "", 200)
                    sourceSize.width: 200
                    sourceSize.height: 200
                    fillMode: Image.PreserveAspectCrop
                    asynchronous: true
                }
            }

            Text {
                anchors.top: cover.bottom
                anchors.topMargin: 8
                anchors.horizontalCenter: parent.horizontalCenter
                width: 168
                color: entry.current ? "#4fc3f7" : "white"
                font.pixelSize: 22
                elide: Text.ElideRight
                text: entry.modelData.title
            }
        }
    }

    Text {
        id: hints

        anchors.left: parent.left
        anchors.leftMargin: 96
        anchors.bottom: parent.bottom
        anchors.bottomMargin: 24
        color: "#546e7a"
        font.pixelSize: 24
        text: queue.activeFocus ? qsTr("OK  play this    ▲  back")
                                : qsTr("OK  play / pause    ◀ ▶  previous / next    ▼  queue")
    }
}
