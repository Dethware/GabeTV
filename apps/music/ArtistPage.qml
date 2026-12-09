pragma ComponentBehavior: Bound

import QtQuick

// An artist: their name, and their albums as a grid of covers, oldest first.
FocusScope {
    id: page

    required property NavidromeClient client
    required property string artistId

    signal albumChosen(string id)

    readonly property string tag: "artist-" + artistId
    // The artist with their albums in `album`; null until Navidrome answers.
    property var artist: null
    readonly property var albums: artist ? (artist.album || []).slice().sort((a, b) => (a.year || 0) - (b.year || 0)) : []

    Component.onCompleted: client.artist(artistId, tag)

    Connections {
        target: page.client

        function onAnswered(tag, result) {
            if (tag === page.tag)
                page.artist = result
        }
    }

    Text {
        id: name

        x: 48
        y: 40
        width: parent.width - 96
        height: 100
        verticalAlignment: Text.AlignVCenter
        color: "white"
        font.pixelSize: 48
        font.weight: Font.DemiBold
        elide: Text.ElideRight
        text: page.artist ? page.artist.name : ""
    }

    GridView {
        id: grid

        readonly property int columns: 6

        anchors.left: parent.left
        anchors.right: parent.right
        anchors.top: name.bottom
        anchors.bottom: parent.bottom
        anchors.leftMargin: 32
        anchors.rightMargin: 32
        anchors.topMargin: 16
        clip: true
        focus: true
        cellWidth: Math.floor(width / columns)
        cellHeight: cellWidth + 80
        model: page.albums
        highlightMoveDuration: 150
        preferredHighlightBegin: 0
        preferredHighlightEnd: height - cellHeight
        highlightRangeMode: GridView.ApplyRange

        Keys.onReturnPressed: page.albumChosen(page.albums[currentIndex].id)
        Keys.onEnterPressed: page.albumChosen(page.albums[currentIndex].id)

        delegate: CoverTile {
            required property var modelData

            cover: page.client.coverUrl(modelData.coverArt || "", 320)
            title: modelData.name
            subtitle: modelData.year ? String(modelData.year) : ""
        }
    }

    Text {
        anchors.centerIn: grid
        visible: grid.count === 0
        color: "#90a4ae"
        font.pixelSize: 36
        text: page.client.error !== "" ? page.client.error : page.artist ? qsTr("No albums.") : qsTr("Loading…")
    }
}
