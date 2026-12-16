pragma ComponentBehavior: Bound

import QtQuick
import TvShared.Input
import TvShared.Ui

// An artist: their name, and their albums as a grid of covers, oldest first. OK opens an
// album, OK held its menu.
FocusScope {
    id: page

    required property NavidromeClient client
    required property Library library
    required property var actions
    required property string artistId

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

        x: Theme.margin
        y: 32
        width: parent.width - 2 * Theme.margin
        height: 100
        verticalAlignment: Text.AlignVCenter
        color: Theme.text
        font.pixelSize: 48
        font.weight: Font.DemiBold
        elide: Text.ElideRight
        text: page.artist ? page.artist.name : ""
    }

    GridView {
        id: grid

        readonly property int columns: 5

        anchors.left: parent.left
        anchors.right: parent.right
        anchors.top: name.bottom
        anchors.bottom: parent.bottom
        anchors.leftMargin: Theme.margin - 16
        anchors.rightMargin: Theme.margin - 16
        anchors.topMargin: 16
        clip: true
        focus: true
        cellWidth: Math.floor(width / columns)
        cellHeight: cellWidth + 90
        model: albums
        highlightMoveDuration: 150
        preferredHighlightBegin: 0
        preferredHighlightEnd: height - cellHeight
        highlightRangeMode: GridView.ApplyRange

        Keys.onPressed: event => okHold.press(event)
        Keys.onReleased: event => okHold.release(event)
        onActiveFocusChanged: if (!activeFocus) okHold.cancel()

        delegate: CoverTile {
            required property var item

            width: grid.cellWidth
            height: grid.cellHeight
            client: page.client
            coverArt: item.coverArt || ""
            title: item.name
            subtitle: item.year ? String(item.year) : ""
            highlighted: GridView.isCurrentItem && grid.activeFocus
        }
    }

    HoldOk {
        id: okHold

        onClicked: if (grid.currentItem) page.actions.openAlbum(grid.currentItem.item.id)
        onHeld: if (grid.currentItem) page.actions.listMenu("album", grid.currentItem.item)
    }

    Text {
        anchors.centerIn: grid
        visible: grid.count === 0
        color: Theme.muted
        font.pixelSize: 36
        text: page.listing.status === Listing.Failed ? page.listing.error : page.artist ? qsTr("No albums.") : qsTr("Loading…")
    }
}
