pragma ComponentBehavior: Bound

import QtQuick
import "Format.js" as Format

// An album or a playlist (one of albumId, playlistId): the cover with Play and Shuffle under
// it, and its tracks at the right. OK on a track plays the whole list from it. Left and Right
// move between the buttons and the tracks.
FocusScope {
    id: page

    required property NavidromeClient client
    required property Player player
    property string albumId
    property string playlistId

    // Play, Shuffle or a track was chosen.
    signal played()

    readonly property string tag: "album-" + (albumId || playlistId)
    // The album or the playlist, with its tracks in `song`; null until Navidrome answers.
    property var list: null
    readonly property var tracks: list ? list.song || [] : []
    // A playlist's or a compilation's tracks name their artists.
    readonly property bool showArtists: playlistId !== "" || (list && list.isCompilation) || false

    function play(start, shuffle) {
        if (tracks.length === 0)
            return
        player.playTracks(tracks, start, shuffle)
        played()
    }

    Component.onCompleted: {
        if (albumId !== "")
            client.album(albumId, tag)
        else
            client.playlist(playlistId, tag)
    }

    Connections {
        target: page.client

        function onAnswered(tag, result) {
            if (tag === page.tag)
                page.list = result
        }
    }

    Column {
        id: side

        x: 96
        y: 96
        width: 520
        spacing: 24

        Rectangle {
            width: parent.width
            height: width
            radius: 8
            color: "#1d252c"

            Image {
                anchors.fill: parent
                source: page.list ? page.client.coverUrl(page.list.coverArt || "", 600) : ""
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
            wrapMode: Text.Wrap
            maximumLineCount: 2
            elide: Text.ElideRight
            text: page.list ? page.list.name : ""
        }

        Text {
            width: parent.width
            color: "#90a4ae"
            font.pixelSize: 28
            elide: Text.ElideRight
            text: {
                if (!page.list)
                    return ""
                const parts = [page.playlistId !== "" ? "" : page.list.artist, page.list.year,
                               Format.count(page.tracks.length, qsTr("track"), qsTr("tracks")),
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
                KeyNavigation.right: shuffleButton
                onActivated: page.play(0, false)
            }

            PlainButton {
                id: shuffleButton

                text: qsTr("Shuffle")
                KeyNavigation.right: trackList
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
        anchors.topMargin: 96
        anchors.bottom: parent.bottom
        anchors.bottomMargin: 48
        clip: true
        model: page.tracks
        highlightMoveDuration: 150
        preferredHighlightBegin: height / 3
        preferredHighlightEnd: height * 2 / 3
        highlightRangeMode: ListView.ApplyRange

        Keys.onLeftPressed: playButton.forceActiveFocus()
        Keys.onReturnPressed: page.play(currentIndex, false)
        Keys.onEnterPressed: page.play(currentIndex, false)

        delegate: Rectangle {
            id: row

            required property var modelData
            required property int index

            readonly property bool highlighted: ListView.isCurrentItem && ListView.view.activeFocus
            readonly property bool playing: page.player.current.id === modelData.id

            width: ListView.view.width
            height: 84
            radius: 8
            color: highlighted ? "white" : "transparent"

            Text {
                id: number

                anchors.left: parent.left
                anchors.leftMargin: 24
                anchors.verticalCenter: parent.verticalCenter
                width: 64
                color: row.highlighted ? "#101418" : row.playing ? "#4fc3f7" : "#90a4ae"
                font.pixelSize: 28
                text: row.playing ? "▶" : page.playlistId !== "" ? row.index + 1 : (row.modelData.track || "")
            }

            Column {
                anchors.left: number.right
                anchors.right: length.left
                anchors.rightMargin: 24
                anchors.verticalCenter: parent.verticalCenter

                Text {
                    width: parent.width
                    color: row.highlighted ? "#101418" : row.playing ? "#4fc3f7" : "white"
                    font.pixelSize: 30
                    elide: Text.ElideRight
                    text: row.modelData.title
                }

                Text {
                    width: parent.width
                    visible: page.showArtists
                    color: row.highlighted ? "#37474f" : "#90a4ae"
                    font.pixelSize: 24
                    elide: Text.ElideRight
                    text: row.modelData.artist || ""
                }
            }

            Text {
                id: length

                anchors.right: parent.right
                anchors.rightMargin: 24
                anchors.verticalCenter: parent.verticalCenter
                color: row.highlighted ? "#37474f" : "#90a4ae"
                font.pixelSize: 26
                text: Format.time((row.modelData.duration || 0) * 1000)
            }
        }
    }

    Text {
        anchors.centerIn: trackList
        visible: !page.list
        color: "#90a4ae"
        font.pixelSize: 36
        text: page.client.error !== "" ? page.client.error : qsTr("Loading…")
    }
}
