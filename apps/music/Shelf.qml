pragma ComponentBehavior: Bound

import QtQuick
import TvShared.Input
import TvShared.Ui

// A row of albums on Home, with its title: Left and Right move along it, OK opens an album,
// OK held its menu. It keeps its place while focus is in another row.
FocusScope {
    id: shelf

    required property NavidromeClient client
    property string title
    property var model

    signal albumChosen(var album)
    signal menuRequested(var album)

    implicitHeight: heading.height + row.height + 16

    Text {
        id: heading

        x: Theme.margin
        color: shelf.activeFocus ? Theme.text : Theme.muted
        font.pixelSize: 34
        font.weight: Font.DemiBold
        text: shelf.title
    }

    ListView {
        id: row

        Nav.container: true

        anchors.top: heading.bottom
        anchors.topMargin: 8
        anchors.left: parent.left
        anchors.right: parent.right
        anchors.leftMargin: Theme.margin - 16
        height: 440
        focus: true
        orientation: ListView.Horizontal
        clip: true
        model: shelf.model
        highlightMoveDuration: 150
        preferredHighlightBegin: 0
        preferredHighlightEnd: width - 350
        highlightRangeMode: ListView.ApplyRange

        Keys.onPressed: event => okHold.press(event)
        Keys.onReleased: event => okHold.release(event)
        onActiveFocusChanged: if (!activeFocus) okHold.cancel()

        delegate: CoverTile {
            required property var item

            width: 350
            height: row.height
            client: shelf.client
            coverArt: item.coverArt || ""
            title: item.name
            subtitle: item.artist || ""
            highlighted: ListView.isCurrentItem && row.activeFocus
        }
    }

    HoldOk {
        id: okHold

        onClicked: if (row.currentItem) shelf.albumChosen(row.currentItem.item)
        onHeld: if (row.currentItem) shelf.menuRequested(row.currentItem.item)
    }
}
