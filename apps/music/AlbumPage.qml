pragma ComponentBehavior: Bound

import QtQuick
import TvShared.Input
import TvShared.Ui
import "Format.js" as Format

// An album or a playlist (one of albumId, playlistId): at the left the cover, the artist (OK
// opens their page), Play and Shuffle; at the right the tracks. OK on a track plays the list
// from it, OK held its menu (play next, add to the queue, its artist, its album). Left and
// Right move between the two sides.
FocusScope {
    id: page

    required property NavidromeClient client
    required property Library library
    required property Player player
    required property var actions
    property string albumId
    property string playlistId

    // The album or the playlist, filling itself in.
    readonly property Listing listing: albumId !== "" ? library.album(albumId) : library.playlist(playlistId)
    // Its details once there, null until then.
    readonly property var list: listing.status === Listing.Ready ? listing.info : null
    readonly property bool isPlaylist: playlistId !== ""
    // A playlist's or a compilation's tracks name their artists.
    readonly property bool showArtists: isPlaylist || (list && list.isCompilation) || false

    // From the player bar wrapping around: the artist, or Play.
    function enterTop() {
        if (artistButton.visible)
            artistButton.forceActiveFocus()
        else
            playButton.forceActiveFocus()
    }

    function play(start, shuffle) {
        if (listing.items.count > 0)
            player.playTracks(listing.items.all(), start, shuffle)
    }

    Column {
        id: side

        x: 96
        y: 64
        width: 480
        spacing: 20

        CoverArt {
            width: parent.width
            height: width
            size: 600
            client: page.client
            coverArt: page.list ? page.list.coverArt || "" : ""
            title: page.list ? page.list.name : ""
        }

        Text {
            width: parent.width
            color: Theme.text
            font.pixelSize: 40
            font.weight: Font.DemiBold
            wrapMode: Text.Wrap
            maximumLineCount: 2
            elide: Text.ElideRight
            text: page.list ? page.list.name : ""
        }

        // The artist, to their page.
        TabButton {
            id: artistButton

            x: -32
            visible: !page.isPlaylist && !!page.list && !!page.list.artistId
            width: Math.min(implicitWidth, side.width + 64)
            text: page.list ? page.list.artist || "" : ""
            KeyNavigation.down: playButton
            KeyNavigation.right: trackList.count > 0 ? trackList : null
            onActivated: page.actions.openArtist(page.list.artistId)
        }

        Text {
            width: parent.width
            color: Theme.muted
            font.pixelSize: 26
            elide: Text.ElideRight
            text: {
                if (!page.list)
                    return ""
                const parts = [page.list.year, Format.count(page.listing.items.count, qsTr("track"), qsTr("tracks")),
                               Format.time((page.list.duration || 0) * 1000)]
                return parts.filter(part => !!part).join("  ·  ")
            }
        }

        Row {
            spacing: 24

            PlainButton {
                id: playButton

                text: qsTr("Play")
                focus: true
                KeyNavigation.up: artistButton.visible ? artistButton : null
                KeyNavigation.right: shuffleButton
                onActivated: page.play(0, false)
            }

            PlainButton {
                id: shuffleButton

                text: qsTr("Shuffle")
                KeyNavigation.up: artistButton.visible ? artistButton : null
                KeyNavigation.right: trackList.count > 0 ? trackList : null
                onActivated: page.play(0, true)
            }
        }
    }

    ListView {
        id: trackList

        anchors.left: side.right
        anchors.leftMargin: 80
        anchors.right: parent.right
        anchors.rightMargin: 96
        anchors.top: parent.top
        anchors.topMargin: 64
        anchors.bottom: parent.bottom
        anchors.bottomMargin: 24
        clip: true
        model: page.listing.items
        highlightMoveDuration: 150
        preferredHighlightBegin: height / 3
        preferredHighlightEnd: height * 2 / 3
        highlightRangeMode: ListView.ApplyRange

        KeyNavigation.left: shuffleButton
        KeyNavigation.priority: KeyNavigation.AfterItem
        Keys.onPressed: event => okHold.press(event)
        Keys.onReleased: event => okHold.release(event)
        onActiveFocusChanged: if (!activeFocus) okHold.cancel()

        delegate: Rectangle {
            id: row

            required property var item
            required property int index

            readonly property bool highlighted: ListView.isCurrentItem && ListView.view.activeFocus
            readonly property bool playing: page.player.current.id === item.id

            width: ListView.view.width
            height: 84
            radius: Theme.radius
            color: highlighted ? Theme.focus : "transparent"

            Text {
                id: number

                anchors.left: parent.left
                anchors.leftMargin: 24
                anchors.verticalCenter: parent.verticalCenter
                width: 64
                color: row.highlighted ? Theme.textOnFocus : row.playing ? Theme.accent : Theme.muted
                font.pixelSize: 28
                text: row.playing ? "▶" : page.isPlaylist ? row.index + 1 : (row.item.track || "")
            }

            Column {
                anchors.left: number.right
                anchors.right: length.left
                anchors.rightMargin: 24
                anchors.verticalCenter: parent.verticalCenter

                Text {
                    width: parent.width
                    color: row.highlighted ? Theme.textOnFocus : row.playing ? Theme.accent : Theme.text
                    font.pixelSize: 30
                    elide: Text.ElideRight
                    text: row.item.title
                }

                Text {
                    width: parent.width
                    visible: page.showArtists
                    color: row.highlighted ? Theme.mutedOnFocus : Theme.muted
                    font.pixelSize: 24
                    elide: Text.ElideRight
                    text: row.item.artist || ""
                }
            }

            Text {
                id: length

                anchors.right: parent.right
                anchors.rightMargin: 24
                anchors.verticalCenter: parent.verticalCenter
                color: row.highlighted ? Theme.mutedOnFocus : Theme.muted
                font.pixelSize: 26
                text: Format.time((row.item.duration || 0) * 1000)
            }
        }
    }

    HoldOk {
        id: okHold

        onClicked: page.play(trackList.currentIndex, false)
        onHeld: page.actions.trackMenu(page.listing.items.all(), trackList.currentIndex, page.isPlaylist)
    }

    Text {
        anchors.centerIn: trackList
        visible: !page.list
        color: Theme.muted
        font.pixelSize: 36
        text: page.listing.status === Listing.Failed ? page.listing.error : qsTr("Loading…")
    }
}
