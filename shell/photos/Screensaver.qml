import QtQuick
import QtQuick.Effects
import TvShell.Common
import TvShell.Photos
import TvShell.Weather

// The photo screensaver: photos from the chosen Immich albums, one at a time on a timer, in an
// order shuffled once when it starts. Left/right browse (the screensaver stays), OK opens the
// photo in the viewer, other keys end it (IdleController). The time and the weather now, and
// the photo's date and place, move between slots on the screen's left and right sides
// (OLED); without albums the time and weather are all there is.
//
// It starts invisible and fades in once the first photo is up (or after a few seconds), so
// the screen never goes black first. The next run's order and its first photo are prepared
// as soon as a run ends (and at startup), so a run usually starts at once.
FocusScope {
    id: saver

    required property ImmichClient immich
    required property ScreensaverSettings settings
    // The place whose weather shows with the time.
    required property WeatherForecast weather
    // True while shown: starts a new run (new order) each time.
    property bool running

    readonly property var assets: immich.screensaverAssets
    readonly property bool slideshow: settings.albums.length > 0 && assets.length > 0
    // The photo to show (left/right and the timer move it) and the one shown or sliding in.
    property int index: 0
    property int shownIndex: -1
    // The direction of the last move, for the slide.
    property int lastDirection: 1
    property bool started

    signal photoOpened(int index)

    function urlAt(i) {
        return assets.length > 0 ? immich.imageUrl(assets[(i + assets.length) % assets.length].id, "fullsize") : ""
    }

    // The background needs only a small rendition: Immich's thumbnail.
    function backgroundUrlAt(i) {
        return assets.length > 0 && settings.background !== "black"
                ? immich.imageUrl(assets[(i + assets.length) % assets.length].id, "thumbnail") : ""
    }

    function step(direction) {
        if (!slideshow)
            return
        index = (index + direction + assets.length) % assets.length
        lastDirection = direction
        advance.restart()
        sync()
    }

    // Brings the screen to `index`. One transition at a time: presses during a slide only move
    // `index`, and the next slide (straight to the latest photo) starts when this one ends.
    // The photo loads into the hidden layer and is revealed once loaded.
    function sync() {
        if (!slideshow || layerA.animating || layerB.animating)
            return
        const incoming = layerA.front ? layerB : layerA
        if (index === shownIndex) {
            incoming.pending = false
            return
        }
        incoming.direction = shownIndex < 0 ? 0 : lastDirection
        incoming.photoIndex = index
        incoming.pending = true
        incoming.source = urlAt(index)
        if (incoming.ready)
            incoming.reveal()
    }

    function start() {
        started = true
        index = 0
        advance.restart()
        sync()
    }

    function fadeIn() {
        if (opacity < 1 && !fade.running)
            fade.start()
    }

    // The albums the prepared order is for.
    property string preparedFor

    function prepare() {
        preparedFor = settings.albums.join(",")
        if (settings.albums.length > 0)
            immich.loadScreensaver(settings.albums)
    }

    function photoRevealing(layer) {
        fadeIn()
        if (Date.now() - textsMoved >= 60 * 1000)
            moveTexts()
        shownIndex = layer.photoIndex
        if (settings.background !== "black")
            (backdropA.z > backdropB.z ? backdropB : backdropA).load(backgroundUrlAt(shownIndex))
    }

    onRunningChanged: {
        started = false
        index = 0
        shownIndex = -1
        layerA.reset()
        layerB.reset()
        backdropA.reset()
        backdropB.reset()
        fade.stop()
        opacity = 0
        placeTexts()
        if (!running)
            prepare() // the next run's order
        else if (settings.albums.length === 0)
            opacity = 1 // the clock
        else if (assets.length > 0)
            start() // prepared
        else
            prepare()
    }

    onAssetsChanged: if (running && !started && assets.length > 0) start()

    Component.onCompleted: prepare()

    Connections {
        target: saver.settings
        function onChanged() {
            if (!saver.running && saver.settings.albums.join(",") !== saver.preparedFor)
                saver.prepare()
        }
    }

    opacity: 0

    NumberAnimation {
        id: fade
        target: saver
        property: "opacity"
        to: 1
        duration: 600
    }

    // A slow network or a failed load: show what there is (black, or the clock) after a while.
    Timer {
        interval: 4000
        running: saver.running && saver.opacity < 1
        onTriggered: saver.fadeIn()
    }

    Keys.onLeftPressed: step(-1)
    Keys.onRightPressed: step(1)
    Keys.onReturnPressed: if (slideshow) photoOpened(index)
    Keys.onEnterPressed: if (slideshow) photoOpened(index)

    Timer {
        id: advance
        interval: saver.settings.interval * 1000
        repeat: true
        running: saver.running && saver.slideshow
        onTriggered: saver.step(1)
    }

    Rectangle {
        anchors.fill: parent
        color: "black"
    }

    // Backgrounds: they crossfade in place under the sliding photos.
    Item {
        anchors.fill: parent
        visible: saver.settings.background !== "black"

        PhotoBackdrop {
            id: backdropA
            anchors.fill: parent
            other: backdropB
            mode: saver.settings.background
        }

        PhotoBackdrop {
            id: backdropB
            anchors.fill: parent
            other: backdropA
            mode: saver.settings.background
        }
    }

    ScreensaverLayer {
        id: layerA
        other: layerB
        transition: saver.settings.transition
        onRevealing: saver.photoRevealing(layerA)
        onRevealed: saver.sync()
    }

    ScreensaverLayer {
        id: layerB
        other: layerA
        transition: saver.settings.transition
        onRevealing: saver.photoRevealing(layerB)
        onRevealed: saver.sync()
    }

    // The current photo and its neighbours, preloaded at the same size (Qt's image cache hands
    // them over). Between runs that is the next run's first photo.
    Repeater {
        model: saver.slideshow ? [-1, 0, 1] : []
        delegate: PhotoLayer {
            required property int modelData
            visible: false
            source: saver.urlAt(saver.index + modelData)
        }
    }

    // And their backgrounds' thumbnails (decoded at a different size, so only fetched here).
    Repeater {
        model: saver.slideshow && saver.settings.background !== "black" ? [-1, 0, 1] : []
        delegate: Image {
            required property int modelData
            visible: false
            asynchronous: true
            sourceSize: Qt.size(96, 54)
            source: saver.backgroundUrlAt(saver.index + modelData)
        }
    }

    // When the time and the date and place last moved.
    property real textsMoved: 0

    // The time to the bottom right, the date and place to the bottom left.
    function placeTexts() {
        textsMoved = Date.now()
        timeSpot.place(1, 2, 0)
        infoSpot.place(0, 2, 0)
    }

    // A small nudge for a slot in `row`: in from the top or the bottom, or up or down from
    // the middle.
    function shiftFor(row) {
        return row === 1 ? (Math.random() - 0.5) * 80 : Math.random() * 80
    }

    // Both to new slots: the time to another of the six (left or right, top, middle or
    // bottom), the date and place to a slot on the other side, so they never meet. Each
    // always leaves its slot: sliding off only to come back nearby looks like a mistake.
    function moveTexts() {
        textsMoved = Date.now()
        textMover.restart()
        let side
        let row
        do {
            side = Math.floor(Math.random() * 2)
            row = Math.floor(Math.random() * 3)
        } while (side === timeSpot.side && row === timeSpot.row)
        timeSpot.moveTo(side, row, shiftFor(row))
        let infoRow
        do
            infoRow = Math.floor(Math.random() * 3)
        while (1 - side === infoSpot.side && infoRow === infoSpot.row)
        infoSpot.moveTo(1 - side, infoRow, shiftFor(infoRow))
    }

    // Over photos they move with a photo, at most once a minute (or after 5 minutes on the
    // same one); without photos, every minute.
    Timer {
        id: textMover
        interval: saver.slideshow ? 5 * 60 * 1000 : 60 * 1000
        repeat: true
        running: saver.running
        onTriggered: saver.moveTexts()
    }

    // Date and place, bottom left to start with.
    EdgeRoamer {
        id: infoSpot

        // Above the photo layers (they raise themselves to z 1 when revealed).
        z: 2

        PhotoInfo {
            id: info

            alignRight: infoSpot.side === 1
            visible: saver.slideshow && saver.settings.showInfo && hasInfo
        }
    }

    // A new photo's date and place wait while the old ones move out of sight.
    Binding {
        target: info
        property: "asset"
        value: saver.slideshow && saver.shownIndex >= 0 ? saver.assets[saver.shownIndex] : null
        when: !infoSpot.leaving
        restoreMode: Binding.RestoreNone
    }

    // The time and the weather now, bottom right to start with. Over photos: outlined like the
    // photo's date. Without photos (no albums chosen, or nothing loaded yet): dimmed.
    EdgeRoamer {
        id: timeSpot

        z: 2

        Row {
            id: timeAndWeather

            spacing: 32
            opacity: saver.slideshow ? 1 : 0.5

            layer.enabled: saver.slideshow
            layer.effect: MultiEffect {
                shadowEnabled: true
                shadowColor: "black"
                shadowBlur: 0.6
                shadowOpacity: 0.9
                shadowHorizontalOffset: 0
                shadowVerticalOffset: 0
            }

            WeatherNow {
                anchors.verticalCenter: parent.verticalCenter
                forecast: saver.weather
                iconSize: 96
                pixelSize: 64
            }

            ClockText {
                anchors.verticalCenter: parent.verticalCenter
                running: saver.running
                color: "white"
                style: Text.Outline
                styleColor: "black"
                font.pixelSize: 96
                font.weight: Font.DemiBold
            }
        }
    }
}
