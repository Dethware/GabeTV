import QtQuick
import TvShared.Ui
import TvShell.Apps
import TvShell.Common
import TvShell.Controllers
import TvShell.Photos
import TvShell.Power
import TvShell.Session
import TvShell.YouTube

// Settings, laid out like Steam's: categories on the left, options on the right.
// Categories: up/down, Right/OK goes into the options. Options: up/down picks, left/right
// changes the value, OK toggles or opens. Back goes out a level; from the categories it leaves.
// The Controllers category has no options: its side shows the controllers themselves.
FocusScope {
    id: page

    required property IdleController idle
    required property DisplaySettings display
    required property ScreensaverSettings screensaver
    required property ViewerSettings viewer
    required property AlbumPlaces places
    required property YouTubeSettings youtube
    required property AppSettings apps
    required property AppRegistry appRegistry
    required property ImmichClient immich
    required property ControllerClient controllers

    signal closed()

    // Seconds; 0 = never.
    readonly property var idleDurations: [0, 60, 120, 300, 600, 900, 1800, 2700, 3600, 7200, 14400]
    // Interface scale multiplier in percent (100 = default for the screen's resolution).
    readonly property var scalePercents: [75, 85, 90, 100, 110, 120, 135, 150]
    readonly property var photoDurations: [5, 10, 15, 30, 60, 120]
    // How long an app stays loaded once left; 0 = until it is closed.
    readonly property var closeDurations: [0, 600, 1800, 3600]
    // How long a web app stays open once left; 0 = always.
    readonly property var suspendDurations: [0, 300, 600, 1800, 3600]
    readonly property var transitionKinds: ["slide", "fade", "none"]
    readonly property var backgroundKinds: ["blur", "gradient", "black"]
    // How long an album's place is kept; 0 = not at all, -1 = for good.
    readonly property var placeDurations: [0, 3600, 86400, 604800, 2592000, -1]

    function formatDuration(seconds) {
        if (seconds === 0)
            return qsTr("Never")
        if (seconds < 60)
            return qsTr("%1 seconds").arg(seconds)
        if (seconds < 3600) {
            const minutes = Math.round(seconds / 60)
            return minutes === 1 ? qsTr("1 minute") : qsTr("%1 minutes").arg(minutes)
        }
        const hours = Math.round(seconds / 3600)
        return hours === 1 ? qsTr("1 hour") : qsTr("%1 hours").arg(hours)
    }

    // The next value in `values` from `current` (which may not be one of them).
    function stepIn(values, current, direction) {
        let index = values.indexOf(current)
        if (index < 0) {
            index = values.findIndex(value => value > current)
            if (index < 0)
                index = values.length
            if (direction > 0)
                index -= 1
        }
        return values[Math.max(0, Math.min(values.length - 1, index + direction))]
    }

    function transitionName(transition) {
        return transition === "slide" ? qsTr("Slide") : transition === "fade" ? qsTr("Crossfade") : qsTr("None")
    }

    function backgroundName(background) {
        return background === "blur" ? qsTr("Blurred photo") : background === "gradient" ? qsTr("Colour gradient") : qsTr("Black")
    }

    function placeDurationName(seconds) {
        switch (seconds) {
        case 0: return qsTr("No")
        case 3600: return qsTr("For an hour")
        case 86400: return qsTr("For a day")
        case 604800: return qsTr("For a week")
        case 2592000: return qsTr("For a month")
        default: return qsTr("Always")
        }
    }

    function cycle(values, current, direction) {
        return values[(values.indexOf(current) + direction + values.length) % values.length]
    }

    // A switch for one SponsorBlock category.
    function skipOption(label, category) {
        return { label: label,
                 value: () => youtube.skipCategories.includes(category) ? qsTr("On") : qsTr("Off"),
                 change: d => youtube.toggleSkip(category),
                 activate: () => youtube.toggleSkip(category) }
    }

    // Whether one kind of YouTube video keeps playing when YouTube is left.
    function backgroundOption(label, kind) {
        return { label: label,
                 value: () => youtube.backgroundKinds.includes(kind) ? qsTr("Keeps playing") : qsTr("Pauses"),
                 change: d => youtube.toggleBackground(kind),
                 activate: () => youtube.toggleBackground(kind) }
    }

    // How long one app stays loaded once left.
    function closeOption(label, app, fallback) {
        return { label: label,
                 value: () => {
                     const seconds = app in apps.closeAfter ? apps.closeAfter[app] : fallback
                     return seconds === 0 ? qsTr("Stays loaded")
                                          : qsTr("Closes after %1").arg(formatDuration(seconds))
                 },
                 change: d => {
                     const seconds = app in apps.closeAfter ? apps.closeAfter[app] : fallback
                     apps.setCloseAfter(app, stepIn(closeDurations, seconds, d))
                 } }
    }

    function albumsText() {
        const count = screensaver.albums.length
        return count === 0 ? qsTr("None (clock)") : count === 1 ? qsTr("1 album") : qsTr("%1 albums").arg(count)
    }

    // The category that shows ControllersPane instead of options.
    readonly property int controllersCategory: 2
    readonly property bool showingControllers: categories.currentIndex === controllersCategory
    // What Right and OK go into from the categories.
    readonly property Item detail: showingControllers ? controllersPane : options

    readonly property var categoryOptions: [
        // Power
        [
            { label: qsTr("Screensaver after"),
              value: () => formatDuration(idle.screensaverAfter),
              change: d => idle.screensaverAfter = stepIn(idleDurations, idle.screensaverAfter, d) },
            { label: qsTr("Turn the screen off after"),
              value: () => formatDuration(idle.screenOffAfter),
              change: d => idle.screenOffAfter = stepIn(idleDurations, idle.screenOffAfter, d) },
            { label: qsTr("Sleep after"),
              value: () => formatDuration(idle.suspendAfter),
              change: d => idle.suspendAfter = stepIn(idleDurations, idle.suspendAfter, d) },
        ],
        // Display
        [
            { label: qsTr("Interface scale"),
              value: () => {
                  const pct = Math.round(display.scale * 100)
                  return display.restartNeeded ? qsTr("%1 % (applies on close)").arg(pct) : qsTr("%1 %").arg(pct)
              },
              change: d => display.scale = stepIn(scalePercents, Math.round(display.scale * 100), d) / 100.0 },
        ],
        // Controllers: ControllersPane
        [],
        // Screensaver
        [
            { label: qsTr("Albums"),
              value: () => albumsText(),
              activate: () => albumPicker.open() },
            { label: qsTr("Show each photo for"),
              value: () => formatDuration(screensaver.interval),
              change: d => screensaver.interval = stepIn(photoDurations, screensaver.interval, d) },
            { label: qsTr("Transition"),
              value: () => transitionName(screensaver.transition),
              change: d => screensaver.transition = cycle(transitionKinds, screensaver.transition, d) },
            { label: qsTr("Background"),
              value: () => backgroundName(screensaver.background),
              change: d => screensaver.background = cycle(backgroundKinds, screensaver.background, d) },
            { label: qsTr("Show date and place"),
              value: () => screensaver.showInfo ? qsTr("On") : qsTr("Off"),
              change: d => screensaver.showInfo = !screensaver.showInfo,
              activate: () => screensaver.showInfo = !screensaver.showInfo },
        ],
        // Photos (the viewer)
        [
            { label: qsTr("Transition"),
              value: () => transitionName(viewer.transition),
              change: d => viewer.transition = cycle(transitionKinds, viewer.transition, d) },
            { label: qsTr("Background"),
              value: () => backgroundName(viewer.background),
              change: d => viewer.background = cycle(backgroundKinds, viewer.background, d) },
            { label: qsTr("Go back to the last photo of an album"),
              value: () => placeDurationName(places.keepFor),
              change: d => places.keepFor = placeDurations[Math.max(0, Math.min(placeDurations.length - 1,
                                                          placeDurations.indexOf(places.keepFor) + d))] },
        ],
        // Apps: what happens to an app that is left with nothing playing
        [
            { label: qsTr("Web app suspend time"),
              value: () => apps.webAppSuspendAfter === 0 ? qsTr("Never")
                                                         : qsTr("After %1").arg(formatDuration(apps.webAppSuspendAfter)),
              change: d => apps.webAppSuspendAfter = stepIn(suspendDurations, apps.webAppSuspendAfter, d) },
        ].concat(appRegistry.apps.filter(a => a.closeAfterConfigurable).map(a =>
            closeOption(a.closeAfterLabel.length > 0 ? a.closeAfterLabel
                                                     : qsTr("%1, left with nothing playing").arg(a.name),
                        a.id, Math.max(0, a.defaultCloseAfter))
        )),
        // YouTube: what keeps playing when it is left, what SponsorBlock skips
        [
            backgroundOption(qsTr("Songs (cover only), when you leave YouTube"), "song"),
            backgroundOption(qsTr("Music videos, when you leave YouTube"), "music-video"),
            backgroundOption(qsTr("Podcasts, when you leave YouTube"), "podcast"),
            backgroundOption(qsTr("Other videos, when you leave YouTube"), "video"),
            skipOption(qsTr("Skip sponsors"), "sponsor"),
            skipOption(qsTr("Skip self-promotion"), "selfpromo"),
            skipOption(qsTr("Skip like and subscribe reminders"), "interaction"),
            skipOption(qsTr("Skip intros"), "intro"),
            skipOption(qsTr("Skip outros and credits"), "outro"),
            skipOption(qsTr("Skip recaps and previews"), "preview"),
            skipOption(qsTr("Skip non-music parts of music videos"), "music_offtopic"),
            skipOption(qsTr("Skip filler and tangents"), "filler"),
        ],
    ]

    Keys.onBackPressed: categories.activeFocus ? page.closed() : categories.forceActiveFocus()
    Keys.onEscapePressed: categories.activeFocus ? page.closed() : categories.forceActiveFocus()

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
        text: qsTr("Settings")
    }

    ListView {
        id: categories

        anchors.left: parent.left
        anchors.top: heading.bottom
        anchors.bottom: parent.bottom
        anchors.margins: 48
        width: 400
        spacing: 8
        focus: true
        model: [qsTr("Power"), qsTr("Display"), qsTr("Controllers"), qsTr("Screensaver"), qsTr("Photos"), qsTr("Apps"), qsTr("YouTube")]

        delegate: SettingRow {
            required property string modelData
            required property int index

            width: ListView.view.width
            height: 72
            label: modelData
            current: categories.currentIndex === index
            focused: current && categories.activeFocus
        }

        Keys.onRightPressed: page.detail.forceActiveFocus()
        Keys.onReturnPressed: page.detail.forceActiveFocus()
        Keys.onEnterPressed: page.detail.forceActiveFocus()
    }

    ListView {
        id: options

        anchors.left: categories.right
        anchors.right: parent.right
        anchors.top: heading.bottom
        anchors.bottom: parent.bottom
        anchors.margins: 48
        spacing: 8
        keyNavigationWraps: false
        visible: !page.showingControllers
        model: page.categoryOptions[categories.currentIndex]

        delegate: SettingRow {
            required property var modelData

            width: ListView.view.width
            label: modelData.label
            value: modelData.value()
            // An option that only opens something has nothing to step through.
            adjustable: modelData.change !== undefined
            current: ListView.isCurrentItem && options.activeFocus
            focused: current
        }

        Keys.onLeftPressed: { const o = model[currentIndex]; if (o.change) o.change(-1) }
        Keys.onRightPressed: { const o = model[currentIndex]; if (o.change) o.change(1) }
        Keys.onReturnPressed: { const o = model[currentIndex]; if (o.activate) o.activate() }
        Keys.onEnterPressed: { const o = model[currentIndex]; if (o.activate) o.activate() }
    }

    AlbumPicker {
        id: albumPicker

        anchors.fill: parent
        immich: page.immich
        screensaver: page.screensaver

        onClosed: options.forceActiveFocus()
    }

    ControllersPane {
        id: controllersPane

        anchors.fill: options
        visible: page.showingControllers
        controllers: page.controllers
        awake: page.idle.state === IdleController.Active
        overlay: page

        onTestRequested: unit => controllerTest.open(unit)
    }

    ControllerTest {
        id: controllerTest

        anchors.fill: parent
        controllers: page.controllers

        onClosed: controllersPane.forceActiveFocus()
    }

    // Left with Home while the test was open: it doesn't stay open behind.
    onVisibleChanged: if (!visible) controllerTest.close()
}
