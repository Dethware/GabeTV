import QtQuick

// A cover in a grid with its title and a line under it: an album, an artist, a playlist. Every
// jwz mixtape has the same cover, so the title is always there to tell them apart.
Item {
    id: tile

    property url cover
    property string title
    property string subtitle

    readonly property bool highlighted: GridView.isCurrentItem && GridView.view.activeFocus

    width: GridView.view.cellWidth
    height: GridView.view.cellHeight

    Column {
        anchors.fill: parent
        anchors.margins: 16
        spacing: 12

        Rectangle {
            width: parent.width
            height: width
            radius: 8
            color: "#1d252c"
            border.color: "white"
            border.width: tile.highlighted ? 6 : 0

            Image {
                anchors.fill: parent
                anchors.margins: parent.border.width
                source: tile.cover
                sourceSize.width: 320
                sourceSize.height: 320
                fillMode: Image.PreserveAspectCrop
                asynchronous: true
                smooth: true
                mipmap: true
            }
        }

        Text {
            width: parent.width
            color: "white"
            font.pixelSize: 26
            font.weight: Font.DemiBold
            elide: Text.ElideRight
            text: tile.title
        }

        Text {
            width: parent.width
            color: "#90a4ae"
            font.pixelSize: 22
            elide: Text.ElideRight
            text: tile.subtitle
        }
    }
}
