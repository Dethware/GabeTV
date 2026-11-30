import QtQuick
import TvShell.Common
import TvShell.Steam

FocusScope {
    id: place

    required property SteamLibrary library
    property bool onScreen: true
    // The game that is running (frozen behind the shell), "" for none.
    property string runningAppId

    // OK on a game. Whoever listens starts it (library.launch(appId)).
    signal launchRequested(string appId, string name)

    // Pick up games installed or removed while a game or Steam had the screen.
    onOnScreenChanged: if (onScreen) library.reload()

    FitGrid {
        id: grid

        readonly property string runningAppId: place.runningAppId

        anchors.fill: parent
        anchors.margins: 32
        focus: true
        model: place.library
        designWidth: 320
        designHeight: 480
        highlightMoveDuration: 120

        delegate: GameTile {}

        Keys.onReturnPressed: request()
        Keys.onEnterPressed: request()

        function request() {
            const tile = currentItem as GameTile
            if (tile)
                place.launchRequested(tile.appId, tile.name)
        }
    }

    Text {
        anchors.centerIn: parent
        visible: grid.count === 0
        color: "white"
        font.pixelSize: 32
        text: qsTr("No installed games found")
    }
}
