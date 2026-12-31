import QtQuick
import TvShell.Apps
import TvShell.Assistant
import TvShell.Audio
import TvShell.Common
import TvShell.Controllers
import TvShell.Photos
import TvShell.Power
import TvShell.Session
import TvShell.Steam
import TvShared.Input
import TvShared.Ui
import TvShell.Weather
import TvShell.YouTube

Window {
    id: root

    visible: true
    visibility: Window.FullScreen
    color: Theme.background
    title: qsTr("tvshell")

    // "home", "settings", "photos" (an album's or memory's grid) or "viewer".
    property string page: "home"
    // When the shell stepped aside for Quick Access (ms timestamp, 0 = not pending).
    property double quickAccessHandoff: 0
    // Where an app with returnToOrigin goes back to on LeaveApp: the page it was opened from,
    // or Steam or the game if one of them had the screen when a remote shortcut opened it.
    property string originPage: "home"
    property bool originWasSteam: false
    property bool originWasGame: false
    // The managed app that has the screen in place of the shell, or null.
    property ManagedApp shownApp: null
    // The screen was turned off over a running game: back to the game when it's on again.
    property bool gameOnWake: false
    // What was on screen when the menu opened, and when Settings opened (see whatIsInFront):
    // what dismissing the menu, or closing Settings, goes back to.
    property string menuOver: "shell"
    property string settingsOver: "shell"
    // Settings opened over an app: the app, and the shell's page under it.
    property ManagedApp settingsApp: null
    property string settingsReturnPage: "home"
    readonly property var apps: appRegistry.apps
    // What the top bar shows while it isn't shown: whichever eligible app plays; otherwise the
    // most recently played paused background app; otherwise a mixed app (e.g. YouTube) while what
    // it has keeps playing when left or leaving paused it; otherwise an audio-only app while it
    // has a track. null for nothing.
    readonly property ManagedApp barApp: {
        let playing = null
        let lastBackground = null
        let mixed = null
        let audio = null
        for (const app of appRegistry.apps) {
            if (!app.nowPlayingBar || app === shownApp || !app.running)
                continue
            const eligible = app.audioOnly ? app.title.length > 0 : (app.background || app.pausedWhileAway)
            if (!eligible)
                continue
            if (app.playing && !playing)
                playing = app
            else if (app === appRegistry.lastPlayed && app.background && !lastBackground)
                lastBackground = app
            else if (!app.audioOnly && !mixed)
                mixed = app
            else if (app.audioOnly && !audio)
                audio = app
        }
        return playing || lastBackground || mixed || audio
    }
    // Resolved Home tile entries from [home] items ("app:<id>", "steam:<appId>").
    readonly property var homeItems: {
        steamLibrary.count
        const result = []
        for (const entry of appRegistry.homeItems) {
            if (entry.startsWith("app:")) {
                const app = appRegistry.app(entry.substring(4))
                if (app)
                    result.push({ entryId: entry, kind: "app", id: app.id, app: app, name: "", cover: "" })
            } else if (entry.startsWith("steam:")) {
                const id = entry.substring(6)
                if (steamLibrary.hasGame(id)) {
                    result.push({
                        entryId: entry,
                        kind: "steam",
                        id: id,
                        app: null,
                        name: steamLibrary.name(id),
                        cover: steamLibrary.cover(id)
                    })
                }
            }
        }
        return result
    }

    // Show a managed app, starting it if needed and continuing it if leaving it paused it.
    // The shell stays on screen until its window is there. What plays in the background goes
    // on until the app plays something itself (AppRegistry pauses other playing apps).
    function openApp(app) {
        if (!app || shownApp === app)
            return
        if (app.returnToOrigin) {
            originPage = page
            // Coming from another app the shell wasn't on screen, but Steam didn't have it either.
            const front = whatIsInFront()
            originWasGame = front === "game"
            originWasSteam = front === "steam"
        }
        leaveApp()
        app.start()
        app.resume()
        shownApp = app
    }

    // Back to the shell. What plays on in the background (by the Settings: music, podcasts)
    // carries on; anything else pauses. What happens to the app then is up to Settings (Apps)
    // and its manifest: it stays, or it closes after a while; a game stays parked until opened
    // again or closed.
    function leaveApp() {
        if (!shownApp)
            return
        const app = shownApp
        if (!app.background)
            app.pauseWhileAway()
        shownApp = null
    }

    // What has the screen: "app" (a managed app), "game" (a running game), "steam" (Steam's
    // own interface) or "shell".
    function whatIsInFront() {
        if (shownApp !== null)
            return "app"
        if (baseLayer.gameRunning && !runningGame.frozen)
            return "game"
        if (baseLayer.available && !baseLayer.onScreen)
            return "steam"
        return "shell"
    }

    // Back to what had the screen before the shell came in front for the menu or Settings.
    // An app gets it back by itself (BaseLayer.frontApp) once the shell has nothing to show.
    function returnTo(front) {
        if (front === "game")
            returnToGame()
        else if (front === "steam")
            baseLayer.claim = false
    }

    // An app's own way back (LeaveApp) when returnToOrigin is set: to where it was opened from.
    function leaveAppToOrigin() {
        if (originWasGame) {
            originWasGame = false
            originWasSteam = false
            returnToGame()
            return
        }
        const toSteam = originWasSteam
        originWasGame = false
        originWasSteam = false
        leaveApp()
        showPage(originPage)
        if (toSteam)
            baseLayer.claim = false
    }

    function anyDialogVisible() {
        return menuDialog.visible || gameDialog.visible || steamGoneDialog.visible
                || runningGameDialog.visible || tileMenu.visible || parkedDialog.visible
    }

    // Star / media Play/Pause from anywhere. Controls an on-screen photo video or shown media
    // app; otherwise only background playback (never parked games). Leaves the screensaver up.
    function togglePlayPause() {
        const onPhotoViewer = idle.state === IdleController.Active && shownApp === null
                              && (baseLayer.onScreen || !baseLayer.available)
                              && page === "viewer" && !anyDialogVisible()
        if (onPhotoViewer && photoViewer.videoActive) {
            photoViewer.activate()
            return
        }
        const frontOnScreen = idle.state === IdleController.Active && !menuDialog.visible
                              && (baseLayer.frontAppOnScreen || !baseLayer.available)
        const app = appRegistry.playPauseTarget(frontOnScreen)
        if (onPhotoViewer && photoViewer.asset && !photoViewer.asset.isImage && (!app || !app.playing)) {
            photoViewer.activate()
            return
        }
        if (app)
            app.togglePlay()
    }

    function closeDialogs() {
        if (menuDialog.visible)
            menuDialog.close()
        if (gameDialog.visible)
            gameDialog.close()
        if (tileMenu.visible)
            tileMenu.close()
        if (parkedDialog.visible)
            parkedDialog.close()
        if (runningGameDialog.visible)
            runningGameDialog.close()
    }

    // A remote shortcut key (configured in tvshell.conf [keys]): open its app from anywhere.
    function openShortcut(key) {
        const app = appRegistry.shortcutApp(key)
        if (!app)
            return
        idle.wake()
        closeDialogs()
        if (shownApp === app) {
            baseLayer.claim = true
            return
        }
        if (!app.returnToOrigin)
            showPage("home")
        openApp(app)
        stepInFrontOfGame()
        baseLayer.claim = true
    }

    // Automation (D-Bus OpenApp, e.g. incoming call): wake the screen if off (returning to
    // sleep quickly if nobody interacts) and bring the requested app to the front.
    function openAppByAutomation(appId) {
        const app = appRegistry.app(appId)
        if (!app)
            return
        idle.wakeByAutomation()
        closeDialogs()
        if (shownApp === app) {
            baseLayer.claim = true
            return
        }
        if (!app.returnToOrigin)
            showPage("home")
        openApp(app)
        stepInFrontOfGame()
        baseLayer.claim = true
    }

    function showPage(name) {
        const leavingSettings = page === "settings" && name !== "settings"
        page = name
        // Settings left some other way (Home): nothing to go back to.
        if (name !== "settings") {
            settingsOver = "shell"
            settingsApp = null
        }
        if (leavingSettings && displaySettings.restartNeeded) {
            displaySettings.applyIfNeeded()
            return
        }
        if (name === "settings")
            settingsPage.forceActiveFocus()
        else if (name === "photos")
            photoGrid.forceActiveFocus()
        else if (name === "viewer")
            photoViewer.forceActiveFocus()
        else
            home.forceActiveFocus()
    }

    function openAlbum(albumId, name) {
        immich.loadAlbum(albumId)
        photoGrid.title = name
        photoGrid.assets = Qt.binding(() => immich.albumAssets)
        photoGrid.loading = Qt.binding(() => immich.albumLoading)
        photoGrid.open("album:" + albumId)
        showPage("photos")
    }

    function openMemory(memory) {
        photoGrid.title = memory.title
        photoGrid.assets = memory.assets
        photoGrid.loading = false
        photoGrid.open("memory:" + memory.id)
        showPage("photos")
    }

    function openHomeItem(item) {
        if (item.kind === "app")
            openApp(item.app)
        else if (item.kind === "steam")
            launchGame(item.id, item.name)
    }

    function openHomeMenu(item) {
        if (item.kind === "app") {
            tileMenu.app = item.app
            tileMenu.title = item.app.name
            tileMenu.open()
        } else if (item.kind === "steam") {
            if (baseLayer.gameRunning && String(baseLayer.game) === item.id) {
                runningGameDialog.gameName = item.name
                runningGameDialog.open()
            } else {
                launchGame(item.id, item.name)
            }
        }
    }

    // Starting a game from the shell. With a Switch game parked: ask first whether to close
    // it (it holds half the machine's memory). With music playing in the background: ask.
    property string pendingGame
    property string pendingGameName

    function launchGame(appId, name) {
        // Not without Steam's client. Gone under a game: its tile goes back to it, any other
        // asks about Steam first.
        if (!steamWatch.running) {
            if (steamWatch.gone && baseLayer.gameRunning) {
                if (String(baseLayer.game) === appId)
                    returnToGame()
                else
                    offerSteamRecovery()
            }
            return
        }
        // One game at a time: the running one's tile goes back to it, any other asks.
        if (baseLayer.gameRunning) {
            if (String(baseLayer.game) === appId) {
                returnToGame()
            } else {
                const running = steamLibrary.name(String(baseLayer.game))
                runningGameDialog.gameName = running.length > 0 ? running : qsTr("A game")
                runningGameDialog.open()
            }
            return
        }
        pendingGame = appId
        pendingGameName = name
        const parked = apps.find(app => app.confirmBeforeGame && app.running)
        if (parked) {
            parkedDialog.app = parked
            parkedDialog.title = qsTr("Start %1?").arg(name)
            parkedDialog.open()
        } else {
            launchPendingGame()
        }
    }

    function launchPendingGame() {
        // What plays on in the background: YouTube or the music player.
        const playingOn = apps.find(app => app.playing && app.background)
        if (playingOn) {
            gameDialog.app = playingOn
            gameDialog.title = qsTr("Start %1?").arg(pendingGameName)
            gameDialog.open()
        } else {
            steamLibrary.launch(pendingGame)
        }
    }

    // The shell comes in front of a running game, which freezes: Steam would keep feeding it
    // the controllers, so it would play along with every press made in the shell.
    function stepInFrontOfGame() {
        gameOnWake = false
        if (baseLayer.gameRunning && !runningGame.frozen)
            runningGame.freeze()
    }

    // Back to the running game: it runs again and gets the screen.
    function returnToGame() {
        gameOnWake = false
        leaveApp()
        runningGame.thaw()
        baseLayer.showGame()
    }

    // Steam's client is gone and a game still runs: the shell takes the screen and asks.
    function offerSteamRecovery() {
        stepInFrontOfGame()
        idle.wake()
        baseLayer.claim = true
        const name = steamLibrary.name(String(baseLayer.game))
        steamGoneDialog.message = name.length > 0 ? qsTr("%1 is still running, but without Steam.").arg(name)
                                                  : qsTr("A game is still running, but without Steam.")
        steamGoneDialog.open()
    }

    // Settings, over whatever had the screen (`front`, from whatIsInFront); closing it goes
    // back there. Over an app, the app is left (it pauses unless it plays on in the
    // background) and opened again afterwards.
    function openSettings(front) {
        // Already open (Settings from the menu opened over it): it keeps where it goes back to.
        if (page === "settings") {
            showPage("settings")
            return
        }
        const app = front === "app" ? shownApp : null
        const returnPage = page
        leaveApp()
        showPage("settings")
        settingsOver = front
        settingsApp = app
        settingsReturnPage = returnPage
    }

    function closeSettings() {
        const front = settingsOver
        const app = settingsApp
        showPage(settingsReturnPage)
        if (displaySettings.restartNeeded)
            return
        if (front === "app" && app !== null)
            openApp(app)
        else
            returnTo(front)
    }

    function openMenu() {
        menuOver = whatIsInFront()
        stepInFrontOfGame()
        idle.wake()
        baseLayer.claim = true
        menuDialog.open()
    }

    // Steam button / Quick Access → Steam gets the screen. Home → back to the shell.
    // Power: short → screen off (again → on); held → the menu. All of them also over a
    // running game, which freezes while the shell is in front of it.
    BaseLayer {
        id: baseLayer
        window: root
        overGame: runningGame.frozen
        // The shell itself takes the screen for the screensaver, screen off and the menu; the
        // app gets it back afterwards.
        frontApp: root.shownApp !== null && root.shownApp.ready && idle.state === IdleController.Active
                  && !menuDialog.visible ? root.shownApp.appId : 0
        // Over a frozen game, Steam's menu goes over the game, running again.
        onSteamMenuOpened: {
            if (runningGame.frozen)
                root.returnToGame()
            else
                claim = false
        }
        // Home: back to the shell, where it was left. Pressed there: to the Home place.
        onHomePressed: {
            if (steamWatch.gone && gameRunning) {
                root.offerSteamRecovery()
                return
            }
            const alreadyHome = onScreen && root.page === "home" && !menuDialog.visible
                              && idle.state === IdleController.Active
            root.stepInFrontOfGame()
            idle.wake()
            claim = true
            root.closeDialogs()
            root.leaveApp()
            root.showPage("home")
            if (alreadyHome) {
                topBar.currentTab = 0
                homePlace.forceActiveFocus()
            }
        }
        // The remote's shortcut keys (configured in tvshell.conf [keys]).
        onYoutubePressed: root.openShortcut("youtube")
        onNetflixPressed: root.openShortcut("netflix")
        onMutePressed: systemVolume.toggleMute()
        onPlayPausePressed: root.togglePlayPause()
        onPowerPressed: {
            if (menuDialog.visible) {
                menuDialog.dismiss()
                return
            }
            if (gameRunning && !runningGame.frozen && idle.state === IdleController.Active) {
                root.stepInFrontOfGame()
                root.gameOnWake = true
            }
            idle.togglePower()
        }
        onPowerHeld: root.openMenu()
        onInputActivity: idle.activity()
    }

    // The TV is just a screen: off when the screen sleeps, on when it wakes.
    TvPower {
        on: !idle.screenSleeping
    }

    IdleController {
        id: idle
        // Also over a managed app: a paused film or an untouched menu gets the screensaver too.
        counting: baseLayer.onScreen || baseLayer.frontAppOnScreen || !baseLayer.available
        // Foreground activity: a video that is playing, wherever it plays. Not a music track
        // that only shows its cover; that is background (audioPlaying). The visualizer on
        // screen while something plays is watched too.
        watching: photoViewer.playing || (root.shownApp !== null && root.shownApp.playing && !root.shownApp.coverOnly)
                  || (root.shownApp !== null && root.shownApp.watchesPlayback && root.apps.some(app => app.playing))
        // What plays on in the background (music, podcasts; shown or not): screensaver and a
        // black screen as usual, but
        // the sound's signal stays and the machine doesn't sleep.
        audioPlaying: root.apps.some(app => app.playing && app.background)
        // With the Chromecast remote the machine sleeps only once it has let go: then it can
        // wake the machine.
        remoteConnected: remoteLink.connected
        remoteMustLetGo: remoteLink.mustLetGo
        onAboutToSleep: {
            for (const app of root.apps)
                app.pause()
        }
        // Screen off over something playing (the remote's Power): it pauses. Music goes on.
        onStateChanged: {
            if (state !== IdleController.Active && root.shownApp !== null && !root.shownApp.background)
                root.shownApp.pause()
            if (state === IdleController.Active && root.gameOnWake)
                root.returnToGame()
        }
    }

    // Installed managed apps discovered from ~/apps/**/app.json, with their Home tile list
    // ([home] items) and remote shortcut bindings ([keys]).
    AppRegistry {
        id: appRegistry

        settings: appSettings
        shownApp: root.shownApp
        activeApp: idle.state === IdleController.Active && !menuDialog.visible
                   && (baseLayer.claim || !baseLayer.available) ? root.shownApp : null
        onAppExited: app => {
            if (root.shownApp === app)
                root.shownApp = null
        }
    }

    // The Joy-Cons and the Pro Controller, as the controller service reports them.
    ControllerClient {
        id: controllerClient
    }

    // Back at the top level of a managed app: it asks for the shell, like Home. An app with
    // returnToOrigin goes back to where it was opened from.
    ShellService {
        onLeaveAppRequested: {
            if (root.shownApp && root.shownApp.returnToOrigin)
                root.leaveAppToOrigin()
            else
                root.leaveApp()
        }
        onOpenAppRequested: appId => root.openAppByAutomation(appId)
        // Home on a Joy-Con does what Home on the remote does.
        onControllerHomePressed: baseLayer.homePressed()
    }

    PowerActions {
        id: powerActions
    }

    // Which remote is paired and whether it holds its Bluetooth connection, for the idle chain.
    RemoteLink {
        id: remoteLink
    }

    // The remote's Assistant button and microphone.
    RemoteAssistant {
        id: assistant
        onListeningChanged: if (listening) idle.wake()
    }

    // The voice assistant's service, which gets what is said.
    AssistantClient {
        id: assistantClient
        remote: assistant
        searchService: baseLayer.frontAppOnScreen && root.shownApp !== null && root.shownApp.voiceSearch
                       ? root.shownApp.mediaKindName : ""
    }

    // Quick Access gives no X11 signal; Steam's log is the only trace of it. Stepping aside moves
    // the focus to Steam, which sometimes closes Quick Access again about a second later
    // (seen once of three tries): re-open it once if that happens.
    SteamLog {
        onQuickAccessOpened: {
            if (baseLayer.onScreen && runningGame.frozen) {
                root.returnToGame()
            } else if (baseLayer.onScreen && !baseLayer.gameRunning) {
                root.quickAccessHandoff = Date.now()
                baseLayer.claim = false
            }
        }
        onQuickAccessClosed: {
            if (root.quickAccessHandoff > 0 && Date.now() - root.quickAccessHandoff < 2000)
                baseLayer.toggleQuickAccess()
            root.quickAccessHandoff = 0
        }
    }

    GamepadInput {
        window: root
        enabled: root.active && (baseLayer.onScreen || !baseLayer.available)
        // Screensaver and screen off end with a button, never with a brushed stick or trackpad.
        sticks: idle.state === IdleController.Active
        // Steam gone: its virtual pads are too; read the controller service's directly.
        steamPadsOnly: !steamWatch.gone
        onActivity: idle.activity()
        // LB/RB: previous/next place, directly (only on the home screen, not over dialogs).
        onShoulderPressed: direction => {
            if (root.page !== "home" || root.anyDialogVisible())
                return
            topBar.step(direction)
            home.currentPlace.forceActiveFocus()
        }
    }

    SteamLibrary {
        id: steamLibrary
    }

    // The running Steam game, frozen while the shell is in front of it.
    RunningGame {
        id: runningGame
        appId: baseLayer.game
        // Ended because Steam was gone: start Steam again.
        onEnded: if (steamWatch.gone) steamWatch.restartSteam()
    }

    // Steam's client gone for good: with a game still running, ask (the game can't be ended
    // and Steam restarted under it: Steam would hide it). Without one, just start Steam again.
    SteamWatch {
        id: steamWatch
        onGoneChanged: {
            if (!gone) {
                steamGoneDialog.close()
            } else if (baseLayer.gameRunning) {
                root.offerSteamRecovery()
            } else {
                restartSteam()
            }
        }
    }

    ImmichClient {
        id: immich
    }

    ImmichMediaProxy {
        id: mediaProxy
    }

    // The weather places, a fixed list for now; the first shows in the top bar and the
    // screensaver.
    WeatherForecast {
        id: blackeberg
        name: "Blackeberg"
        latitude: 59.3486
        longitude: 17.8791
    }

    WeatherForecast {
        id: sodermalm
        name: "Södermalm"
        latitude: 59.3128
        longitude: 18.0758
    }

    WeatherForecast {
        id: vasby
        name: "Upplands Väsby"
        latitude: 59.5184
        longitude: 17.9113
    }


    FocusScope {
        id: home

        readonly property Item currentPlace: [homePlace, games, photos, weatherPlace][topBar.currentTab]

        // Fresh albums and memories each time Photos is opened. (Not from the tab's own change
        // signal: its handler can run before currentPlace has followed the tab.)
        onCurrentPlaceChanged: if (currentPlace === photos) immich.refresh()

        anchors.fill: parent
        focus: true
        visible: root.page === "home"

        // The controller's Start/≡ opens the settings from anywhere on the home page.
        Keys.onMenuPressed: root.openSettings("shell")
        // Back from inside a place: up to the top bar, so there's always a way out.
        Keys.onBackPressed: topBar.forceActiveFocus()
        Keys.onEscapePressed: topBar.forceActiveFocus()

        TopBar {
            id: topBar

            anchors.left: parent.left
            anchors.right: parent.right
            anchors.top: parent.top
            tabs: [qsTr("Home"), qsTr("Games"), qsTr("Photos"), qsTr("Weather")]
            weather: blackeberg

            KeyNavigation.down: home.currentPlace
            onSettingsActivated: root.openSettings("shell")

            // root.barApp while it isn't shown. Background playback (music, podcasts): OK
            // toggles pause. A video paused by leaving: OK opens the app to continue it.
            nowPlayingIcon: root.barApp !== null ? root.barApp.icon : ""
            nowPlayingTitle: root.barApp === null ? ""
                           : root.barApp.title.length > 0 ? root.barApp.title : root.barApp.name
            nowPlayingArtist: root.barApp !== null ? root.barApp.artist : ""
            nowPlayingPaused: root.barApp === null || !root.barApp.playing
            onNowPlayingActivated: {
                if (root.barApp === null)
                    return
                if (root.barApp.background)
                    root.barApp.togglePlay()
                else
                    root.openApp(root.barApp)
            }
        }

        HomePlace {
            id: homePlace

            anchors.left: parent.left
            anchors.right: parent.right
            anchors.top: topBar.bottom
            anchors.bottom: parent.bottom
            visible: home.currentPlace === homePlace
            // Starts here; afterwards only Down, LB/RB, Back and Home move the focus between the
            // bar and the places, so switching tabs with OK keeps it on the bar.
            focus: true

            KeyNavigation.up: topBar
            KeyNavigation.priority: KeyNavigation.AfterItem
            items: root.homeItems
            runningSteamAppId: baseLayer.gameRunning ? String(baseLayer.game) : ""
            onItemOpened: item => root.openHomeItem(item)
            onMenuRequested: item => root.openHomeMenu(item)
        }

        GamesPlace {
            id: games

            anchors.left: parent.left
            anchors.right: parent.right
            anchors.top: topBar.bottom
            anchors.bottom: parent.bottom
            visible: home.currentPlace === games
            library: steamLibrary
            runningAppId: baseLayer.gameRunning ? String(baseLayer.game) : ""
            onLaunchRequested: (appId, name) => root.launchGame(appId, name)
            onScreen: baseLayer.onScreen || !baseLayer.available

            KeyNavigation.up: topBar
            KeyNavigation.priority: KeyNavigation.AfterItem
        }

        PhotosPlace {
            id: photos

            anchors.left: parent.left
            anchors.right: parent.right
            anchors.top: topBar.bottom
            anchors.bottom: parent.bottom
            visible: home.currentPlace === photos
            immich: immich

            onLeftUpward: topBar.forceActiveFocus()
            onAlbumOpened: (albumId, name) => root.openAlbum(albumId, name)
            onMemoryOpened: memory => root.openMemory(memory)
        }

        WeatherPlace {
            id: weatherPlace

            anchors.left: parent.left
            anchors.right: parent.right
            anchors.top: topBar.bottom
            anchors.bottom: parent.bottom
            visible: home.currentPlace === weatherPlace
            forecasts: [blackeberg, sodermalm, vasby]

            KeyNavigation.up: topBar
            KeyNavigation.priority: KeyNavigation.AfterItem
        }
    }

    PhotoGrid {
        id: photoGrid

        anchors.fill: parent
        visible: root.page === "photos"
        immich: immich
        places: albumPlaces

        Keys.onMenuPressed: root.openSettings("shell")
        onClosed: root.showPage("home")
        onPhotoOpened: index => {
            photoViewer.index = index
            root.showPage("viewer")
        }
    }

    PhotoViewer {
        id: photoViewer

        anchors.fill: parent
        visible: root.page === "viewer"
        immich: immich
        mediaProxy: mediaProxy
        settings: viewerSettings
        assets: photoGrid.assets

        Keys.onMenuPressed: root.openSettings("shell")
        onIndexChanged: if (root.page === "viewer") photoGrid.rememberAt(index)
        onClosed: {
            photoGrid.currentIndex = index
            root.showPage("photos")
        }
    }

    SettingsPage {
        id: settingsPage

        anchors.fill: parent
        visible: root.page === "settings"
        idle: idle
        display: displaySettings
        screensaver: screensaverSettings
        viewer: viewerSettings
        youtube: youtubeSettings
        apps: appSettings
        appRegistry: appRegistry
        immich: immich
        controllers: controllerClient
        places: albumPlaces

        // Start, which opens it, closes it too.
        Keys.onMenuPressed: root.closeSettings()
        onClosed: root.closeSettings()
    }

    ChoiceDialog {
        id: gameDialog

        // What plays on in the background.
        property ManagedApp app: null

        anchors.fill: parent
        message: app ? qsTr("%1 is playing.").arg(app.name) : ""
        choices: [qsTr("Pause it and play"), qsTr("Keep it playing"), qsTr("Cancel")]

        onChosen: index => {
            if (index === 0 && app)
                app.pause()
            if (index <= 1)
                steamLibrary.launch(root.pendingGame)
        }
        onClosed: root.showPage(root.page)
    }

    // OK held on an app tile of the Home place.
    ChoiceDialog {
        id: tileMenu

        property ManagedApp app: null
        // The app is loaded: there is something to close.
        readonly property bool loaded: app !== null && app.running

        anchors.fill: parent
        choices: loaded ? [qsTr("Open"), qsTr("Close"), qsTr("Force close"), qsTr("Cancel")]
                        : [qsTr("Open"), qsTr("Cancel")]

        onChosen: index => {
            if (!app)
                return
            if (index === 0)
                root.openApp(app)
            else if (loaded && index === 1)
                app.quit()
            else if (loaded && index === 2)
                app.kill()
        }
        onClosed: root.showPage(root.page)
    }

    ChoiceDialog {
        id: parkedDialog

        property ManagedApp app: null

        anchors.fill: parent
        message: app ? qsTr("%1 is still open.").arg(app.name) : ""
        choices: [qsTr("Close it and play"), qsTr("Keep it open and play"), qsTr("Cancel")]

        onChosen: index => {
            if (index === 0 && app)
                app.quit()
            if (index <= 1)
                root.launchPendingGame()
        }
        onClosed: root.showPage(root.page)
    }

    MenuDialog {
        id: menuDialog

        anchors.fill: parent
        actions: powerActions
        remote: remoteLink

        onClosed: root.showPage(root.page)
        onDismissed: root.returnTo(root.menuOver)
        onSettingsRequested: root.openSettings(root.menuOver)
        onScreenOffRequested: {
            // As with a short Power over a game: back to it when the screen is on again.
            if (root.menuOver === "game")
                root.gameOnWake = true
            idle.screenOff()
        }
        onSleepRequested: idle.sleep()
    }

    ChoiceDialog {
        id: steamGoneDialog

        anchors.fill: parent
        title: qsTr("Steam stopped")
        choices: [qsTr("End the game and start Steam again"), qsTr("Back to the game")]

        onChosen: index => {
            if (index === 0)
                runningGame.end()
            else
                root.returnToGame()
        }
        onClosed: root.showPage(root.page)
    }

    // A game's tile while another game runs.
    ChoiceDialog {
        id: runningGameDialog

        property string gameName

        anchors.fill: parent
        message: qsTr("%1 is still running.").arg(gameName)
        choices: [qsTr("Back to %1").arg(gameName), qsTr("End %1").arg(gameName), qsTr("Cancel")]

        onChosen: index => {
            if (index === 0)
                root.returnToGame()
            else if (index === 1)
                runningGame.end()
        }
        onClosed: root.showPage(root.page)
    }

    DisplaySettings {
        id: displaySettings
    }

    ScreensaverSettings {
        id: screensaverSettings
    }

    ViewerSettings {
        id: viewerSettings
    }

    AlbumPlaces {
        id: albumPlaces
    }

    YouTubeSettings {
        id: youtubeSettings
    }

    AppSettings {
        id: appSettings
    }

    SystemVolume {
        id: systemVolume
        window: root
    }

    Screensaver {
        id: saver

        anchors.fill: parent
        visible: idle.state === IdleController.Screensaver
        running: visible
        immich: immich
        settings: screensaverSettings
        weather: blackeberg

        // The photo opens in the viewer, with the screensaver's order to browse.
        onPhotoOpened: index => {
            photoGrid.title = qsTr("Screensaver")
            photoGrid.assets = saver.assets
            photoGrid.loading = false
            photoGrid.open("")
            photoGrid.currentIndex = index
            photoViewer.index = index
            root.page = "viewer"
            idle.wake()
        }
    }

    // The screensaver takes the keys while it runs; afterwards they go back to the page.
    Connections {
        target: idle
        function onStateChanged() {
            if (idle.state === IdleController.Screensaver)
                saver.forceActiveFocus()
            else if (saver.activeFocus)
                root.showPage(root.page)
        }
    }

    // "Screen off" while music plays keeps the signal (IdleController): black instead.
    Rectangle {
        anchors.fill: parent
        visible: idle.state === IdleController.ScreenOff
        color: "black"
    }

    AssistantIndicator {
        anchors.horizontalCenter: parent.horizontalCenter
        anchors.bottom: parent.bottom
        anchors.bottomMargin: 64
        assistant: assistant
    }

    AssistantMessage {
        anchors.horizontalCenter: parent.horizontalCenter
        anchors.bottom: parent.bottom
        anchors.bottomMargin: 96
        client: assistantClient
    }

    // Last, so it draws over everything.
    VolumeIndicator {
        anchors.right: parent.right
        anchors.top: parent.top
        anchors.margins: 48
        volume: systemVolume
    }
}
