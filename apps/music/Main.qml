// The music player's window: pages on a stack above the player bar, and the menu over both
// (DEVELOPMENT.md, The pages).
//
// The keys between the page and the bar: Up or Down that the page has no use for (Up at its
// top, Down past its last row) goes into the bar; Up from the bar's top row comes back to
// where the page had it, and Down from its buttons wraps around to the page's top
// (the page's enterTop(), or where the page had it). Wrapping over the screen edge (Up at the
// top, Down from the bar) happens only on a fresh press, so holding a direction stops there.
// Back: closes the menu; from the bar, back to the page; on a page, whatever the page does
// with it first (the library: up to its tabs), then the page before, then the shell.
import QtCore
import QtQuick
import QtQuick.Controls
import TvShared.App
import TvShared.Input
import TvShared.Ui

Window {
    id: root

    required property NavidromeClient client
    required property Library library
    required property Player player

    // Shown by gamescope; outside it (on a desktop, while developing), always.
    readonly property bool shown: onScreen.onScreen || !onScreen.available

    width: 1920
    height: 1080
    visible: true
    visibility: Window.FullScreen
    color: Theme.background
    title: "Music"

    // Choices made in the player, kept between runs.
    Settings {
        id: appSettings

        location: StandardPaths.writableLocation(StandardPaths.ConfigLocation) + "/music/music.conf"

        // The library's tab, and the order of Albums and of Compilations (AlbumView.Order).
        property int libraryTab: 0
        property int albumsOrder: 0
        property int compilationsOrder: 0
        // Now playing's tab: "queue" or "lyrics".
        property string nowPlayingTab: "queue"
    }

    // What pages ask of the player as a whole: other pages, the menu.
    QtObject {
        id: appActions

        function openAlbum(id) {
            pages.push(albumPage, {albumId: id})
        }

        function openPlaylist(id) {
            pages.push(albumPage, {playlistId: id})
        }

        function openArtist(id) {
            if (id)
                pages.push(artistPage, {artistId: id})
        }

        // Now playing, on a tab ("" for the one it had).
        function openNowPlaying(tab) {
            if (tab !== "")
                appSettings.nowPlayingTab = tab
            if (!(pages.currentItem instanceof NowPlayingPage))
                pages.push(nowPlayingPage)
            else
                pages.currentItem.forceActiveFocus()
        }

        // `then` with the tracks of an album or playlist, once Navidrome has them.
        function withTracks(listing, then) {
            if (listing.status === Listing.Ready) {
                then(listing.items.all())
                return
            }
            pending.push(listing)
            listing.statusChanged.connect(() => {
                if (listing.status === Listing.Ready)
                    then(listing.items.all())
                pending.splice(pending.indexOf(listing), 1)
            })
        }
        // Listings being waited for, so they live that long.
        property var pending: []

        // The menu for an album or a playlist (`kind`), shown on a tile or a page.
        function listMenu(kind, item) {
            const listing = () => kind === "playlist" ? library.playlist(item.id) : library.album(item.id)
            const items = [
                {text: qsTr("Play"), action: () => withTracks(listing(), tracks => player.playTracks(tracks, 0))},
                {text: qsTr("Shuffle"), action: () => withTracks(listing(), tracks => player.playTracks(tracks, 0, true))},
                {text: qsTr("Play next"), action: () => withTracks(listing(), tracks => player.playNext(tracks))},
                {text: qsTr("Add to queue"), action: () => withTracks(listing(), tracks => player.addToQueue(tracks))},
            ]
            if (kind === "album" && item.artistId)
                items.push({text: qsTr("Go to %1").arg(item.artist), action: () => openArtist(item.artistId)})
            menu.open(item.name, items)
        }

        // The menu for one track of a list (an album's, a playlist's): `tracks` and its index.
        function trackMenu(tracks, index, inPlaylist) {
            const track = tracks[index]
            const items = [
                {text: qsTr("Play from here"), action: () => player.playTracks(tracks, index)},
                {text: qsTr("Play next"), action: () => player.playNext([track])},
                {text: qsTr("Add to queue"), action: () => player.addToQueue([track])},
            ]
            if (track.artistId)
                items.push({text: qsTr("Go to %1").arg(track.artist), action: () => openArtist(track.artistId)})
            if (inPlaylist && track.albumId)
                items.push({text: qsTr("Go to the album"), action: () => openAlbum(track.albumId)})
            menu.open(track.title, items)
        }

        // The menu for an entry of the queue; `move` starts moving it (Now playing does that).
        function queueMenu(index, move) {
            const track = player.queue.get(index)
            const items = [
                {text: qsTr("Play now"), action: () => player.jumpTo(index)},
                {text: qsTr("Move"), action: move},
                {text: qsTr("Remove from the queue"), action: () => player.removeAt(index)},
            ]
            if (track.albumId)
                items.push({text: qsTr("Go to the album"), action: () => openAlbum(track.albumId)})
            menu.open(track.title, items)
        }
    }

    // The pages. Keys they leave alone come here.
    FocusScope {
        id: pageArea

        anchors.left: parent.left
        anchors.right: parent.right
        anchors.top: parent.top
        anchors.bottom: bar.top
        focus: true

        // Up past the top edge wraps to the player bar, only on a fresh press.
        Keys.onUpPressed: event => {
            if (!event.isAutoRepeat)
                bar.enter()
        }
        Keys.onDownPressed: bar.enter()

        StackView {
            id: pages

            anchors.fill: parent
            focus: true
            initialItem: LibraryPage {
                client: root.client
                library: root.library
                player: root.player
                settings: appSettings
                actions: appActions
            }

            // The page that comes on top, or back on top, has the keys.
            onCurrentItemChanged: if (currentItem) currentItem.forceActiveFocus()
        }
    }

    PlayerBar {
        id: bar

        anchors.left: parent.left
        anchors.right: parent.right
        anchors.bottom: parent.bottom
        height: implicitHeight
        client: root.client
        player: root.player

        onLeaveUp: pages.currentItem.forceActiveFocus()
        onLeaveDown: {
            const page = pages.currentItem
            if (page.enterTop)
                page.enterTop()
            else
                page.forceActiveFocus()
        }
        onNowPlayingChosen: tab => appActions.openNowPlaying(tab)
    }

    ActionMenu {
        id: menu

        anchors.fill: parent
    }

    Component {
        id: albumPage

        AlbumPage {
            client: root.client
            library: root.library
            player: root.player
            actions: appActions
        }
    }

    Component {
        id: artistPage

        ArtistPage {
            client: root.client
            library: root.library
            actions: appActions
        }
    }

    Component {
        id: nowPlayingPage

        NowPlayingPage {
            client: root.client
            player: root.player
            settings: appSettings
            actions: appActions
        }
    }

    // Albums added meanwhile show up when the player is opened again.
    onShownChanged: if (shown) library.refreshIfStale()

    OnScreen {
        id: onScreen

        window: root
    }

    ShellClient {
        id: shell

        window: root
        onBackPressed: {
            if (menu.opened)
                menu.close()
            else if (bar.activeFocus)
                pages.currentItem.forceActiveFocus()
            else if (pages.currentItem.back && pages.currentItem.back())
                return
            else if (pages.depth > 1)
                pages.pop()
            else
                shell.leave()
        }
    }

    GamepadInput {
        window: root
        enabled: root.shown && root.active
    }

    // The key that got us on screen is still down: its repeats and release aren't ours.
    FreshKeys {
        window: root
        armed: root.shown
    }
}
