import QtQuick
import TvShared.Ui
import TvShell.Common
import TvShell.Photos

// The photos of an album or a memory. OK opens the viewer, Back leaves. Opened again, it goes
// back to the photo it was last at (AlbumPlaces).
//
// An album arrives a month at a time (`assets` grows). The grid's own list (`tiles`) grows
// with it instead of being replaced, so the tiles already there, their thumbnails and the
// selection stay. Going back to a photo, the grid stays empty until that photo has arrived
// (a whole album takes a second or two) and then starts there, so the first thumbnails
// loaded are the ones on screen.
FocusScope {
    id: page

    required property ImmichClient immich
    required property AlbumPlaces places
    property string title
    property var assets: []
    property bool loading
    property alias currentIndex: grid.currentIndex
    // "album:<id>" or "memory:<id>".
    property string placeKey
    // The photo to start at, until it has arrived ("" = none).
    property string pendingId
    // A key is moving the selection: a change of it now is the viewer's, not the model's.
    property bool moving: false

    signal photoOpened(int index)
    signal closed()

    // After `assets` and `loading` are set.
    function open(key) {
        placeKey = key
        pendingId = places.place(key)
        tiles.clear()
        currentIndex = 0
        sync()
    }

    // The photo at `index` (here or in the viewer) is the one to go back to.
    function rememberAt(index) {
        if (index >= 0 && index < assets.length)
            places.remember(placeKey, assets[index].id)
    }

    // `tiles` follows `assets`: what is new is added; another album or memory starts over.
    function sync() {
        let start = -1
        if (pendingId !== "") {
            start = assets.findIndex(asset => asset.id === pendingId)
            if (start < 0 && loading)
                return
            // There, or not in the album any more.
            pendingId = ""
        }
        let count = tiles.count
        if (count > assets.length || (count > 0 && tiles.get(count - 1).assetId !== assets[count - 1].id)) {
            tiles.clear()
            count = 0
        }
        for (let i = count; i < assets.length; ++i)
            tiles.append({ assetId: assets[i].id, isImage: assets[i].isImage })
        if (start >= 0) {
            currentIndex = start
            grid.positionViewAtIndex(start, GridView.Center)
        }
    }

    onAssetsChanged: sync()
    onLoadingChanged: sync()
    onCurrentIndexChanged: if (moving) rememberAt(currentIndex)

    Keys.onBackPressed: closed()
    Keys.onEscapePressed: closed()

    Rectangle {
        anchors.fill: parent
        color: Theme.background
    }

    Text {
        id: heading

        anchors.left: parent.left
        anchors.top: parent.top
        anchors.margins: 48
        color: "white"
        font.pixelSize: 48
        text: page.loading ? qsTr("%1 (loading…)").arg(page.title) : page.title
    }

    FitGrid {
        id: grid

        anchors.left: parent.left
        anchors.right: parent.right
        anchors.top: heading.bottom
        anchors.bottom: parent.bottom
        anchors.margins: 32
        anchors.rightMargin: 32 - gap
        designWidth: 352
        designHeight: 260
        gap: 16
        focus: true
        model: ListModel {
            id: tiles
        }
        highlightMoveDuration: 120
        cacheBuffer: 1200

        delegate: PhotoTile {
            required property string assetId
            required property bool isImage

            width: grid.cardWidth
            height: grid.cardHeight
            source: page.immich.imageUrl(assetId, "thumbnail")
            whole: true
            video: !isImage
            current: GridView.isCurrentItem && grid.activeFocus
        }

        // Before the grid moves on the key.
        Keys.onPressed: event => {
            page.moving = true
            Qt.callLater(() => page.moving = false)
            event.accepted = false
        }
        Keys.onReturnPressed: page.photoOpened(currentIndex)
        Keys.onEnterPressed: page.photoOpened(currentIndex)
    }
}
