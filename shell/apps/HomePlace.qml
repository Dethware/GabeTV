pragma ComponentBehavior: Bound

import QtQuick
import TvShared.Input
import TvShared.Ui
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

        Keys.onPressed: event => holdOk.press(event)
        Keys.onReleased: event => holdOk.release(event)
        onActiveFocusChanged: if (!activeFocus) holdOk.cancel()

        HoldOk {
            id: holdOk

            onClicked: {
                if (grid.currentIndex >= 0 && grid.currentIndex < place.items.length)
                    place.itemOpened(place.items[grid.currentIndex])
            }
            onHeld: {
                if (grid.currentIndex >= 0 && grid.currentIndex < place.items.length)
                    place.menuRequested(place.items[grid.currentIndex])
            }
        }
    }

    Text {
        anchors.centerIn: parent
        visible: grid.count === 0
        color: Theme.muted
        font.pixelSize: 32
        text: qsTr("No apps installed")
    }
}
