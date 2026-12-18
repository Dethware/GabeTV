pragma ComponentBehavior: Bound

import QtQuick
import TvShared.Input
import TvShared.Ui
import "Format.js" as Format

// What plays: the cover and the track at the left; at the right two tabs, Up next (the queue)
// and Lyrics, the one last chosen kept between runs. The controls are the player bar's.
//
// Up next: OK plays an entry, OK held its menu (play now, move, remove, its album). Moving:
// Up and Down carry the entry, OK or Back put it down. Lyrics: synced ones keep the sung line
// in the middle; plain ones move along as far through them as the track is through itself.
// Both take the keys, to go through them by hand with Up and Down; on synced ones OK goes to
// where the chosen line is sung, and plays from there if it was paused.
FocusScope {
    id: page

    required property NavidromeClient client
    required property Player player
    required property var settings
    required property var actions

    readonly property var track: player.current
    readonly property var lyrics: player.lyrics
    readonly property bool queueTab: settings.nowPlayingTab !== "lyrics"
    // The entry being moved, or -1.
    property int moving: -1
    // What Down from the tabs goes to: the queue, the lyrics, or nothing (the player bar).
    readonly property Item below: queueTab ? (queue.count > 0 ? queue : null)
                                           : (lyricsView.count > 0 ? lyricsView : null)

    // Switching tabs (here or from the player bar): the queue has the keys on Up next, the
    // tabs on Lyrics (Down from them goes into synced lyrics).
    onQueueTabChanged: {
        if (queueTab && queue.count > 0)
            queue.forceActiveFocus()
        else
            tabs.forceActiveFocus()
    }

    // From the player bar wrapping around: the tabs.
    function enterTop() {
        tabs.forceActiveFocus()
    }

    // Back while moving puts the entry down.
    function back() {
        if (moving < 0)
            return false
        moving = -1
        return true
    }

    // Up at the top of the list: to the tabs. On the tabs: not ours (the player bar's).
    Keys.onUpPressed: event => {
        if (tabs.activeFocus)
            event.accepted = false
        else
            tabs.forceActiveFocus()
    }

    Column {
        id: side

        x: 96
        y: 64
        width: 560
        spacing: 16

        CoverArt {
            width: parent.width
            height: width
            size: 600
            client: page.client
            coverArt: page.track.coverArt || ""
            title: page.track.album || ""
        }

        Text {
            width: parent.width
            color: Theme.text
            font.pixelSize: 40
            font.weight: Font.DemiBold
            elide: Text.ElideRight
            text: page.track.title || qsTr("Nothing plays")
        }

        Text {
            width: parent.width
            color: Theme.text
            font.pixelSize: 30
            elide: Text.ElideRight
            text: page.track.artist || ""
        }

        Text {
            width: parent.width
            color: Theme.muted
            font.pixelSize: 26
            elide: Text.ElideRight
            text: [page.track.album, page.track.year].filter(part => !!part).join("  ·  ")
        }
    }

    // Up next and Lyrics.
    FocusScope {
        id: tabs

        anchors.left: side.right
        anchors.leftMargin: 96
        anchors.right: parent.right
        anchors.rightMargin: 96
        anchors.top: parent.top
        anchors.topMargin: 40
        height: 100
        // The keys start here, unless the queue (below, declared later) takes them.
        focus: true

        Row {
            spacing: 16

            TabButton {
                id: queueTabButton

                text: qsTr("Up next")
                selected: page.queueTab
                focus: page.queueTab
                KeyNavigation.right: lyricsTabButton
                KeyNavigation.down: page.below
                onActivated: page.settings.nowPlayingTab = "queue"
            }

            TabButton {
                id: lyricsTabButton

                text: qsTr("Lyrics")
                selected: !page.queueTab
                focus: !page.queueTab
                KeyNavigation.left: queueTabButton
                KeyNavigation.down: page.below
                onActivated: page.settings.nowPlayingTab = "lyrics"
            }
        }
    }

    // Up next: the queue, the current entry marked.
    ListView {
        id: queue

        anchors.left: tabs.left
        anchors.right: tabs.right
        anchors.top: tabs.bottom
        anchors.bottom: parent.bottom
        anchors.bottomMargin: 24
        visible: page.queueTab
        focus: page.queueTab
        clip: true
        model: page.player.queue
        highlightMoveDuration: 150
        preferredHighlightBegin: height / 3
        preferredHighlightEnd: height * 2 / 3
        highlightRangeMode: ListView.ApplyRange
        KeyNavigation.up: queueTabButton
        KeyNavigation.priority: KeyNavigation.AfterItem
        // While moving, Up and Down are the entry's (below).
        keyNavigationEnabled: page.moving < 0

        // Coming to the page: the current entry.
        Component.onCompleted: currentIndex = Math.max(0, page.player.currentIndex)

        Keys.onPressed: event => {
            if (page.moving >= 0 && (event.key === Qt.Key_Up || event.key === Qt.Key_Down)) {
                event.accepted = true
                const to = page.moving + (event.key === Qt.Key_Up ? -1 : 1)
                if (to >= 0 && to < count) {
                    page.player.move(page.moving, to)
                    page.moving = to
                    currentIndex = to
                }
                return
            }
            okHold.press(event)
        }
        Keys.onReleased: event => okHold.release(event)
        onActiveFocusChanged: {
            if (!activeFocus) {
                okHold.cancel()
                page.moving = -1
            }
        }

        delegate: Rectangle {
            id: entry

            required property var item
            required property int index

            readonly property bool highlighted: ListView.isCurrentItem && ListView.view.activeFocus
            readonly property bool current: index === page.player.currentIndex
            readonly property bool moving: index === page.moving

            width: ListView.view.width
            height: 96
            radius: Theme.radius
            color: moving ? Theme.accent : highlighted ? Theme.focus : "transparent"

            CoverArt {
                id: cover

                anchors.left: parent.left
                anchors.leftMargin: 12
                anchors.verticalCenter: parent.verticalCenter
                width: 72
                height: 72
                size: 100
                client: page.client
                coverArt: entry.item.coverArt || ""
                title: entry.item.album || ""
            }

            Column {
                anchors.left: cover.right
                anchors.leftMargin: 20
                anchors.right: length.left
                anchors.rightMargin: 24
                anchors.verticalCenter: parent.verticalCenter

                Text {
                    width: parent.width
                    color: entry.highlighted || entry.moving ? Theme.textOnFocus : entry.current ? Theme.accent : Theme.text
                    font.pixelSize: 30
                    font.weight: entry.current ? Font.DemiBold : Font.Normal
                    elide: Text.ElideRight
                    text: (entry.current ? "▶  " : "") + entry.item.title
                }

                Text {
                    width: parent.width
                    color: entry.highlighted || entry.moving ? Theme.mutedOnFocus : Theme.muted
                    font.pixelSize: 24
                    elide: Text.ElideRight
                    text: entry.moving ? qsTr("Up and Down move it, OK puts it down") : entry.item.artist || ""
                }
            }

            Text {
                id: length

                anchors.right: parent.right
                anchors.rightMargin: 24
                anchors.verticalCenter: parent.verticalCenter
                color: entry.highlighted || entry.moving ? Theme.mutedOnFocus : Theme.muted
                font.pixelSize: 26
                text: Format.time((entry.item.duration || 0) * 1000)
            }
        }
    }

    HoldOk {
        id: okHold

        onClicked: {
            if (page.moving >= 0)
                page.moving = -1
            else
                page.player.jumpTo(queue.currentIndex)
        }
        onHeld: {
            if (page.moving >= 0)
                return
            const index = queue.currentIndex
            page.actions.queueMenu(index, () => {
                page.moving = index
                queue.forceActiveFocus()
            })
        }
    }

    Text {
        anchors.centerIn: queue
        visible: page.queueTab && queue.count === 0
        color: Theme.dim
        font.pixelSize: 36
        text: qsTr("The queue is empty")
    }

    // The lyrics. Without the keys the list follows the song; with them it is the viewer's: a
    // line is chosen (and with synced lyrics, OK goes there).
    ListView {
        id: lyricsView

        // The line being sung; for plain lyrics, as far through them as through the track.
        readonly property int sung: page.lyrics.synced ? page.lyrics.currentLine
                                  : page.player.duration > 0 ? Math.floor(count * page.player.position / page.player.duration) : 0

        anchors.left: tabs.left
        anchors.right: tabs.right
        anchors.top: tabs.bottom
        anchors.bottom: parent.bottom
        anchors.bottomMargin: 24
        visible: !page.queueTab
        clip: true
        interactive: false
        keyNavigationEnabled: activeFocus
        model: page.lyrics.lines
        spacing: 12
        highlightMoveDuration: 400
        highlightMoveVelocity: -1
        preferredHighlightBegin: height / 2 - 40
        preferredHighlightEnd: height / 2 + 40
        highlightRangeMode: ListView.ApplyRange
        KeyNavigation.up: lyricsTabButton
        KeyNavigation.priority: KeyNavigation.AfterItem

        Binding on currentIndex {
            when: !lyricsView.activeFocus
            value: lyricsView.sung
            // Taking the keys keeps the line it was on: the sung one.
            restoreMode: Binding.RestoreNone
        }

        // OK on a synced line: there, playing (a remote without a play key would otherwise
        // need a trip to the bar).
        function goToChosen() {
            if (!page.lyrics.synced)
                return
            page.player.seek(page.lyrics.lines[currentIndex].start)
            if (!page.player.playing)
                page.player.play()
        }

        Keys.onReturnPressed: event => { if (!event.isAutoRepeat) goToChosen() }
        Keys.onEnterPressed: event => { if (!event.isAutoRepeat) goToChosen() }

        delegate: Rectangle {
            id: lyric

            required property var modelData
            required property int index

            readonly property bool chosen: ListView.isCurrentItem && lyricsView.activeFocus
            readonly property bool sung: page.lyrics.synced && index === page.lyrics.currentLine

            width: ListView.view.width
            height: lyricText.height + 16
            radius: Theme.radius
            color: chosen ? Theme.focus : "transparent"

            Text {
                id: lyricText

                x: 16
                y: 8
                width: parent.width - 32
                color: lyric.chosen ? Theme.textOnFocus : !page.lyrics.synced || lyric.sung ? Theme.text : Theme.dim
                font.pixelSize: 40
                font.weight: lyric.sung ? Font.DemiBold : Font.Normal
                wrapMode: Text.Wrap
                text: lyric.modelData.text
            }
        }
    }

    Text {
        anchors.centerIn: lyricsView
        visible: !page.queueTab && lyricsView.count === 0
        color: Theme.dim
        font.pixelSize: 36
        text: page.track.id !== undefined ? qsTr("No lyrics for this track") : ""
    }
}
