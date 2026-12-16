import QtQuick
import TvShared.Ui

// A cover: the picture from Navidrome, or where there is none (most of the jwz mixtapes) a
// tile in a colour of its own with the title on it, so two of them can be told apart.
Rectangle {
    id: art

    required property NavidromeClient client
    property string coverArt
    property string title
    // The size it is drawn at, for asking Navidrome; the screen's pixels are more (scaling).
    property int size: 320
    readonly property int pixels: Math.round(size * Screen.devicePixelRatio)

    readonly property bool pictured: image.status === Image.Ready

    radius: Theme.radius
    // A colour from the title: the same one every time.
    color: {
        let hash = 0
        for (let i = 0; i < title.length; ++i)
            hash = (hash * 31 + title.charCodeAt(i)) % 360
        return Qt.hsla(hash / 360, 0.35, 0.3, 1)
    }
    clip: true

    Text {
        anchors.fill: parent
        anchors.margins: parent.width * 0.08
        visible: !art.pictured
        color: Theme.text
        font.pixelSize: Math.max(18, parent.width * 0.11)
        font.weight: Font.DemiBold
        wrapMode: Text.Wrap
        elide: Text.ElideRight
        verticalAlignment: Text.AlignBottom
        text: art.title
    }

    Image {
        id: image

        anchors.fill: parent
        source: art.coverArt !== "" ? art.client.coverUrl(art.coverArt, art.pixels) : ""
        sourceSize.width: art.pixels
        sourceSize.height: art.pixels
        fillMode: Image.PreserveAspectCrop
        asynchronous: true
        smooth: true
        mipmap: true
        visible: art.pictured
    }
}
