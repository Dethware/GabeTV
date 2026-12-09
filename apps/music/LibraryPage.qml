pragma ComponentBehavior: Bound

import QtQuick
import "Format.js" as Format

// The library: tabs for Albums, Compilations, Artists and Playlists, and a grid of covers
// under the chosen one. Albums and compilations sort by name, artist, recently added or most
// played; Sort, at the right, steps through them. While something is in the queue, Now
// playing sits at the far right.
//
// As the shell's top bar: Left and Right move along the tabs, OK switches to one, Down goes
// into the grid, Up from its first row back to the tabs.
FocusScope {
    id: page

    required property NavidromeClient client
    required property Player player

    signal albumChosen(string id)
    signal artistChosen(string id)
    signal playlistChosen(string id)
    signal nowPlayingChosen()

    readonly property var tabNames: [qsTr("Albums"), qsTr("Compilations"), qsTr("Artists"), qsTr("Playlists")]
    property int currentTab: 0

    readonly property var orders: [
        {name: qsTr("By name"), compare: (a, b) => a.name.localeCompare(b.name)},
        {name: qsTr("By artist"), compare: (a, b) => (a.artist || "").localeCompare(b.artist || "") || (a.year || 0) - (b.year || 0)},
        {name: qsTr("Recently added"), compare: (a, b) => (b.created || "").localeCompare(a.created || "")},
        {name: qsTr("Most played"), compare: (a, b) => (b.playCount || 0) - (a.playCount || 0)},
    ]
    property int order: 0

    // What Navidrome gave, all of it; null until it answers.
    property var allAlbums: null
    property var allArtists: null
    property var allPlaylists: null

    readonly property bool sortable: currentTab <= 1
    readonly property var items: {
        if (currentTab <= 1) {
            if (!allAlbums)
                return []
            const compilations = currentTab === 1
            return allAlbums.filter(album => !!album.isCompilation === compilations).sort(orders[order].compare)
        }
        if (currentTab === 2)
            return allArtists || []
        return allPlaylists || []
    }
    readonly property bool loaded: currentTab <= 1 ? allAlbums !== null
                                 : currentTab === 2 ? allArtists !== null : allPlaylists !== null

    function load() {
        if (!client.configured)
            return
        client.albums(NavidromeClient.ByName, "library-albums")
        client.artists("library-artists")
        client.playlists("library-playlists")
    }

    function choose(item) {
        if (currentTab <= 1)
            albumChosen(item.id)
        else if (currentTab === 2)
            artistChosen(item.id)
        else
            playlistChosen(item.id)
    }

    Component.onCompleted: load()

    Connections {
        target: page.client

        function onAnswered(tag, result) {
            if (tag === "library-albums")
                page.allAlbums = result
            else if (tag === "library-artists")
                page.allArtists = result
            else if (tag === "library-playlists")
                page.allPlaylists = result
        }
    }

    // The tabs, Sort and Now playing.
    FocusScope {
        id: bar

        anchors.left: parent.left
        anchors.right: parent.right
        anchors.top: parent.top
        height: 140
        focus: true

        Row {
            id: tabRow

            anchors.left: parent.left
            anchors.leftMargin: 48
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
                                         : sortButton.visible ? sortButton : nowPlayingButton
                    KeyNavigation.down: grid.count > 0 ? grid : null
                    onActivated: {
                        page.currentTab = index
                        grid.currentIndex = 0
                    }
                }
            }
        }

        Row {
            anchors.right: parent.right
            anchors.rightMargin: 48
            anchors.verticalCenter: parent.verticalCenter
            spacing: 16

            TabButton {
                id: sortButton

                visible: page.sortable
                text: page.orders[page.order].name

                KeyNavigation.left: tabs.itemAt(tabs.count - 1)
                KeyNavigation.right: nowPlayingButton.visible ? nowPlayingButton : null
                KeyNavigation.down: grid.count > 0 ? grid : null
                onActivated: {
                    page.order = (page.order + 1) % page.orders.length
                    grid.currentIndex = 0
                }
                // It can go away under the highlight when the tab changes: not here, the tabs
                // only change with OK on a tab.
            }

            TabButton {
                id: nowPlayingButton

                visible: page.player.queue.length > 0
                width: Math.min(implicitWidth, 560)
                text: (page.player.playing ? "▶  " : "❚❚  ") + (page.player.current.title || "")

                KeyNavigation.left: sortButton.visible ? sortButton : tabs.itemAt(tabs.count - 1)
                KeyNavigation.down: grid.count > 0 ? grid : null
                onActivated: page.nowPlayingChosen()
                onVisibleChanged: if (!visible && activeFocus) tabs.itemAt(page.currentTab).forceActiveFocus()
            }
        }
    }

    GridView {
        id: grid

        readonly property int columns: 6

        anchors.left: parent.left
        anchors.right: parent.right
        anchors.top: bar.bottom
        anchors.bottom: parent.bottom
        anchors.leftMargin: 32
        anchors.rightMargin: 32
        clip: true
        cellWidth: Math.floor(width / columns)
        cellHeight: cellWidth + 80
        model: page.items
        keyNavigationWraps: false
        highlightMoveDuration: 150
        preferredHighlightBegin: 0
        preferredHighlightEnd: height - cellHeight
        highlightRangeMode: GridView.ApplyRange

        Keys.onUpPressed: event => {
            if (currentIndex < columns)
                tabs.itemAt(page.currentTab).forceActiveFocus()
            else
                event.accepted = false
        }
        Keys.onReturnPressed: page.choose(page.items[currentIndex])
        Keys.onEnterPressed: page.choose(page.items[currentIndex])

        delegate: CoverTile {
            required property var modelData

            cover: page.client.coverUrl(modelData.coverArt || "", 320)
            title: modelData.name
            subtitle: page.currentTab <= 1 ? (modelData.artist || "") + (modelData.year ? "  ·  " + modelData.year : "")
                    : page.currentTab === 2 ? Format.count(modelData.albumCount || 0, qsTr("album"), qsTr("albums"))
                    : Format.count(modelData.songCount || 0, qsTr("track"), qsTr("tracks"))
        }
    }

    // Before anything is there: why.
    Text {
        anchors.centerIn: grid
        width: grid.width * 0.7
        visible: grid.count === 0
        color: "#90a4ae"
        font.pixelSize: 36
        horizontalAlignment: Text.AlignHCenter
        wrapMode: Text.Wrap
        text: !page.client.configured ? qsTr("The TV isn't signed in to Navidrome. See the music player's README, Setup.")
            : page.client.error !== "" ? page.client.error
            : !page.loaded ? qsTr("Loading…")
            : qsTr("Nothing here.")
    }
}
