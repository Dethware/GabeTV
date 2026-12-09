pragma ComponentBehavior: Bound

import QtQuick

// An artist: their name, and their albums as a grid of covers, oldest first.
FocusScope {
    id: page

    required property NavidromeClient client
    required property Library library
    required property string artistId

    signal albumChosen(string id)

    // The artist with their albums, filling itself in.
    readonly property Listing listing: library.artist(artistId)
    readonly property var artist: listing.status === Listing.Ready ? listing.info : null

    // One artist's albums by artist are theirs by year.
    AlbumView {
        id: albums

        sourceModel: page.listing.items
        order: AlbumView.ByArtist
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
        model: albums
        highlightMoveDuration: 150
        preferredHighlightBegin: 0
        preferredHighlightEnd: height - cellHeight
        highlightRangeMode: GridView.ApplyRange

        Keys.onReturnPressed: if (currentItem) page.albumChosen(currentItem.item.id)
        Keys.onEnterPressed: if (currentItem) page.albumChosen(currentItem.item.id)

        delegate: CoverTile {
            required property var item

            cover: page.client.coverUrl(item.coverArt || "", 320)
            title: item.name
            subtitle: item.year ? String(item.year) : ""
        }
    }

    Text {
        anchors.centerIn: grid
        visible: grid.count === 0
        color: "#90a4ae"
        font.pixelSize: 36
        text: page.listing.status === Listing.Failed ? page.listing.error : page.artist ? qsTr("No albums.") : qsTr("Loading…")
    }
}
