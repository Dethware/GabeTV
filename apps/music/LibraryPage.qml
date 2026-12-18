pragma ComponentBehavior: Bound

import QtQuick
import TvShared.Input
import TvShared.Ui
import "Format.js" as Format

// The library: tabs for Home, Albums, Compilations, Artists and Playlists, and under them
// Home's rows or a grid of covers. Albums and Compilations each keep an order of their own:
// by name, artist, recently added or most played (Sort, at the right, steps through them).
// The tab and the orders are kept between runs.
//
// As the shell's top bar: Left and Right move along the tabs, OK switches to one, Down goes
// in, and Up at the top of what is under them comes back. Back inside comes back to the tabs
// too (back()); Up from the tabs is the player bar's (Main.qml).
FocusScope {
    id: page

    required property NavidromeClient client
    required property Library library
    required property Player player
    required property var settings
    required property var actions

    readonly property var tabNames: [qsTr("Home"), qsTr("Albums"), qsTr("Compilations"), qsTr("Artists"), qsTr("Playlists")]
    readonly property int currentTab: settings.libraryTab
    readonly property bool albumTab: currentTab === 1 || currentTab === 2

    readonly property var orderNames: [qsTr("By name"), qsTr("By artist"), qsTr("Recently added"), qsTr("Most played")]
    readonly property int order: currentTab === 2 ? settings.compilationsOrder : settings.albumsOrder

    function switchTo(index) {
        settings.libraryTab = index
        grid.currentIndex = 0
    }

    function nextOrder() {
        const next = (order + 1) % orderNames.length
        if (currentTab === 2)
            settings.compilationsOrder = next
        else
            settings.albumsOrder = next
        grid.currentIndex = 0
    }

    // Into the tabs, on the current one (as the shell's top bar does).
    function focusTabs() {
        tabs.itemAt(currentTab).forceActiveFocus()
    }

    // From the player bar wrapping around: the tabs.
    function enterTop() {
        focusTabs()
    }

    // Back inside a tab goes up to the tabs; on the tabs it is the page's to leave.
    function back() {
        if (bar.activeFocus)
            return false
        focusTabs()
        return true
    }

    function choose(item) {
        if (currentTab === 3)
            actions.openArtist(item.id)
        else if (currentTab === 4)
            actions.openPlaylist(item.id)
        else
            actions.openAlbum(item.id)
    }

    function menuFor(item) {
        if (currentTab === 4)
            actions.listMenu("playlist", item)
        else if (currentTab !== 3)
            actions.listMenu("album", item)
    }

    // Up at the top of a tab: to the tabs. On the tabs: not ours (the player bar's).
    Keys.onUpPressed: event => {
        if (bar.activeFocus)
            event.accepted = false
        else
            focusTabs()
    }

    AlbumView {
        id: albums

        sourceModel: page.library.albums
        kind: page.currentTab === 2 ? AlbumView.Compilations : AlbumView.Releases
        order: page.order
    }

    AlbumView {
        id: recentlyAdded

        sourceModel: page.library.albums
        order: AlbumView.RecentlyAdded
    }

    AlbumView {
        id: mostPlayed

        sourceModel: page.library.albums
        order: AlbumView.MostPlayed
        playedOnly: true
    }

    // The tabs and Sort.
    FocusScope {
        id: bar

        anchors.left: parent.left
        anchors.right: parent.right
        anchors.top: parent.top
        height: 130
        focus: true

        Row {
            anchors.left: parent.left
            anchors.leftMargin: Theme.margin
            anchors.verticalCenter: parent.verticalCenter
            spacing: 16

            Repeater {
                id: tabs

                model: page.tabNames

                delegate: TabButton {
                    required property string modelData
                    required property int index

                    text: modelData
                    selected: page.currentTab === index
                    focus: page.currentTab === index

                    KeyNavigation.left: index > 0 ? tabs.itemAt(index - 1) : null
                    KeyNavigation.right: index + 1 < tabs.count ? tabs.itemAt(index + 1)
                                         : sortButton.visible ? sortButton : null
                    KeyNavigation.down: page.currentTab === 0 ? home : grid
                    onActivated: page.switchTo(index)
                }
            }
        }

        TabButton {
            id: sortButton

            anchors.right: parent.right
            anchors.rightMargin: Theme.margin
            anchors.verticalCenter: parent.verticalCenter
            visible: page.albumTab
            text: page.orderNames[page.order]

            KeyNavigation.left: tabs.itemAt(tabs.count - 1)
            KeyNavigation.down: grid
            onActivated: page.nextOrder()
            // The tabs change only with OK on a tab, so it can't vanish under the highlight.
        }
    }

    // Home: rows of albums. A row with nothing in it isn't there.
    ListView {
        id: home

        readonly property var rows: [
            {title: qsTr("Recently played"), model: page.library.recentlyPlayed, count: page.library.recentlyPlayed.count},
            {title: qsTr("Recently added"), model: recentlyAdded, count: recentlyAdded.count},
            {title: qsTr("Most played"), model: mostPlayed, count: mostPlayed.count},
        ].filter(row => row.count > 0)

        anchors.left: parent.left
        anchors.right: parent.right
        anchors.top: bar.bottom
        anchors.bottom: parent.bottom
        visible: page.currentTab === 0
        clip: true
        spacing: 24
        // Up from the first row: the current tab. Said here, because KeyNavigation.down on the
        // tabs otherwise makes the last tab that set it Up's target.
        KeyNavigation.up: tabs.itemAt(page.currentTab)
        KeyNavigation.priority: KeyNavigation.AfterItem
        model: rows
        highlightMoveDuration: 200
        preferredHighlightBegin: 0
        preferredHighlightEnd: 0
        highlightRangeMode: ListView.StrictlyEnforceRange
        keyNavigationEnabled: true

        delegate: Shelf {
            required property var modelData

            width: home.width
            client: page.client
            title: modelData.title
            model: modelData.model
            focus: ListView.isCurrentItem
            onAlbumChosen: album => page.actions.openAlbum(album.id)
            onMenuRequested: album => page.actions.listMenu("album", album)
        }
    }

    // The other tabs: a grid of covers.
    WrapGrid {
        id: grid

        readonly property int columns: 5

        anchors.left: parent.left
        anchors.right: parent.right
        anchors.top: bar.bottom
        anchors.bottom: parent.bottom
        anchors.leftMargin: Theme.margin - 16
        anchors.rightMargin: Theme.margin - 16
        visible: page.currentTab !== 0
        clip: true
        // As Home's: Up from the first row goes to the current tab.
        KeyNavigation.up: tabs.itemAt(page.currentTab)
        cellWidth: Math.floor(width / columns)
        cellHeight: cellWidth + 90
        model: page.albumTab ? albums : page.currentTab === 3 ? page.library.artists : page.library.playlists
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
            subtitle: page.albumTab ? (item.artist || "") + (item.year ? "  ·  " + item.year : "")
                    : page.currentTab === 3 ? Format.count(item.albumCount || 0, qsTr("album"), qsTr("albums"))
                    : Format.count(item.songCount || 0, qsTr("track"), qsTr("tracks"))
            highlighted: GridView.isCurrentItem && grid.activeFocus
        }
    }

    HoldOk {
        id: okHold

        onClicked: if (grid.currentItem) page.choose(grid.currentItem.item)
        onHeld: if (grid.currentItem) page.menuFor(grid.currentItem.item)
    }

    // Before anything is there: why.
    Text {
        anchors.centerIn: page.currentTab === 0 ? home : grid
        width: grid.width * 0.7
        visible: page.currentTab === 0 ? home.count === 0 : grid.count === 0
        color: Theme.muted
        font.pixelSize: 36
        horizontalAlignment: Text.AlignHCenter
        wrapMode: Text.Wrap
        text: !page.client.configured ? qsTr("The TV isn't signed in to Navidrome. See the music player's README, Setup.")
            : page.library.error !== "" ? page.library.error + " " + qsTr("Trying again in half a minute.")
            : !page.library.loaded ? qsTr("Loading…")
            : qsTr("Nothing here.")
    }
}
