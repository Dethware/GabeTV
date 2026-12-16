import QtQuick
import TvShared.Ui

// A cover with its title and a line under it, in a grid or a row: an album, an artist, a
// playlist. Every jwz mixtape has the same cover, so the title is always there to tell them
// apart. Sized by its view's cells.
Item {
    id: tile

    required property NavidromeClient client
    property string coverArt
    property string title
    property string subtitle
    // Focused: a white frame.
    property bool highlighted: false

    Column {
        anchors.fill: parent
        anchors.margins: 16
        spacing: 12

        Item {
            width: parent.width
            height: width

            CoverArt {
                anchors.fill: parent
                anchors.margins: tile.highlighted ? Theme.focusFrame : 0
                client: tile.client
                size: 400
                coverArt: tile.coverArt
                title: tile.title
            }

            Rectangle {
                anchors.fill: parent
                radius: Theme.radius + 2
                color: "transparent"
                border.color: Theme.focus
                border.width: Theme.focusFrame
                visible: tile.highlighted
            }
        }

        Text {
            width: parent.width
            color: Theme.text
            font.pixelSize: 30
            font.weight: Font.DemiBold
            elide: Text.ElideRight
            text: tile.title
        }

        Text {
            width: parent.width
            color: Theme.muted
            font.pixelSize: 25
            elide: Text.ElideRight
            text: tile.subtitle
        }
    }
}
