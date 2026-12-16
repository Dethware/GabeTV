pragma ComponentBehavior: Bound

import QtQuick
import TvShell.Apps
import TvShell.Common

// The first place: configured items (apps and Steam games) at stable positions.
FocusScope {
    id: place

    // Resolved Home entries: { entryId, kind ("app" | "steam"), id, app (ManagedApp), name, cover }.
    property var items: []
    // The Steam game running (frozen behind the shell), "" for none.
    property string runningSteamAppId

    signal itemOpened(var item)
    // OK held on a tile: its menu (close, force close for apps; return/end for a running game).
    signal menuRequested(var item)

    FitGrid {
        id: grid

        anchors.fill: parent
        anchors.margins: 32
        focus: true
        designWidth: 320
        designHeight: 480
        highlightMoveDuration: 120
        model: place.items

        delegate: AppTile {
            required property var modelData
            readonly property ManagedApp app: modelData.app

            name: app ? app.name : modelData.name
            icon: app ? app.icon : modelData.cover
            iconStyle: app ? (app.coverIcon ? "cover" : "logo") : "portrait"
            running: app ? app.running : (place.runningSteamAppId.length > 0 && place.runningSteamAppId === modelData.id)
        }

        // OK opens the tile when it is let go; held for a moment it brings up the tile's
        // menu instead.
        property bool okDown: false

        function isOk(event) {
            return event.key === Qt.Key_Return || event.key === Qt.Key_Enter
        }

        Keys.onPressed: event => {
            if (!isOk(event))
                return
            event.accepted = true
            if (event.isAutoRepeat || okDown)
                return
            okDown = true
            hold.restart()
        }
        Keys.onReleased: event => {
            if (!isOk(event))
                return
            event.accepted = true
            if (event.isAutoRepeat || !okDown)
                return
            okDown = false
            if (hold.running) {
                hold.stop()
                if (grid.currentIndex >= 0 && grid.currentIndex < place.items.length)
                    place.itemOpened(place.items[grid.currentIndex])
            }
        }
        onActiveFocusChanged: {
            if (!activeFocus) {
                okDown = false
                hold.stop()
            }
        }

        Timer {
            id: hold

            interval: 600
            onTriggered: {
                if (grid.currentIndex >= 0 && grid.currentIndex < place.items.length)
                    place.menuRequested(place.items[grid.currentIndex])
            }
        }
    }

    Text {
        anchors.centerIn: parent
        visible: grid.count === 0
        color: "#90a4ae"
        font.pixelSize: 32
        text: qsTr("No apps installed")
    }
}
