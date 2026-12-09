// The music player's window: the library, an album or an artist over it, and Now playing
// (DEVELOPMENT.md). Back goes one page back, and from the library to the shell.
import QtQuick
import QtQuick.Controls
import TvShared.App
import TvShared.Input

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
    color: "#101418"
    title: "Music"

    StackView {
        id: pages

        anchors.fill: parent
        focus: true
        initialItem: LibraryPage {
            client: root.client
            library: root.library
            player: root.player
            onAlbumChosen: id => pages.push(albumPage, {albumId: id})
            onArtistChosen: id => pages.push(artistPage, {artistId: id})
            onPlaylistChosen: id => pages.push(albumPage, {playlistId: id})
            onNowPlayingChosen: pages.push(nowPlayingPage)
        }

        // The page that comes on top, or back on top, has the keys.
        onCurrentItemChanged: if (currentItem) currentItem.forceActiveFocus()
    }

    Component {
        id: albumPage

        AlbumPage {
            client: root.client
            library: root.library
            player: root.player
            onPlayed: pages.push(nowPlayingPage)
        }
    }

    Component {
        id: artistPage

        ArtistPage {
            client: root.client
            library: root.library
            onAlbumChosen: id => pages.push(albumPage, {albumId: id})
        }
    }

    Component {
        id: nowPlayingPage

        NowPlayingPage {
            client: root.client
            player: root.player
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
            if (pages.depth > 1)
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
