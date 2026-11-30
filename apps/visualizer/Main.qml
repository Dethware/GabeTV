pragma ComponentBehavior: Bound

import QtQuick
import TvShared.App
import TvShared.Input
import Visualizer

// The visualizer, full screen (DEVELOPMENT.md): every preset, marked good or off with the
// remote; the good ones change by themselves with the song. The browser shows 16 at a time.
// Back leaves.
Window {
    id: root

    required property string presetsFolder
    required property string texturesFolder
    required property string marksFile
    // What the check found (PresetCheck), if it ran.
    required property string checksFile

    visible: true
    visibility: Window.FullScreen
    color: "black"
    title: qsTr("Visualizer")

    // gamescope shows us (always, outside gamescope).
    readonly property bool shown: onScreen.onScreen || !onScreen.available
    // The browser is open, and the one chosen in it is full screen.
    property bool browsing: false
    property bool browsingFull: false
    readonly property bool fullView: !browsing || browsingFull
    readonly property bool changesByItself: library.mode === PresetLibrary.Mode.Good && root.shown && !root.browsing

    function markText(mark) {
        switch (mark) {
        case PresetLibrary.Mark.Good:
            return qsTr("Good")
        case PresetLibrary.Mark.Off:
            return qsTr("Off")
        case PresetLibrary.Mark.Broken:
            return qsTr("Broken")
        }
        return ""
    }

    function showPreset() {
        if (!root.fullView)
            return
        const details = [library.group, root.markText(library.mark)].filter(part => part.length > 0)
        caption.show(library.name, details.join(" · "))
    }

    function browse() {
        browser.start()
        browsingFull = false
        browsing = true
        browser.forceActiveFocus()
    }

    function openFromBrowser(preset) {
        library.showPreset(preset)
        browsingFull = true
        view.forceActiveFocus()
        root.showPreset()
    }

    // From the full view of the browser: the one before or after it there.
    function stepInBrowser(delta) {
        browser.step(delta)
        library.showPreset(browser.current)
    }

    function backToGrid() {
        browsingFull = false
        browser.poke()
        browser.forceActiveFocus()
    }

    function leaveBrowser() {
        browsing = false
        browsingFull = false
        view.forceActiveFocus()
        root.showPreset()
    }

    // A new song: another good one, unless the last change was only just now (songs skipped
    // one after another).
    function changeWithSong() {
        if (root.changesByItself && !settling.running)
            library.next()
    }

    SoundCapture {
        id: sound
    }

    PresetLibrary {
        id: library

        presetsFolder: root.presetsFolder
        marksFile: root.marksFile
        checksFile: root.checksFile

        onCurrentChanged: {
            root.showPreset()
            settling.restart()
            if (root.changesByItself)
                longest.restart()
        }
        onMarkChanged: root.showPreset()
    }

    TrackWatcher {
        onSongChanged: root.changeWithSong()
    }

    Timer {
        id: settling

        interval: 20 * 1000
    }

    // A stream or a long mix has no new songs: a change after a few minutes all the same.
    Timer {
        id: longest

        interval: 5 * 60 * 1000
        running: root.changesByItself
        repeat: true
        onTriggered: library.next()
    }

    Browser {
        id: browser

        anchors.fill: parent
        visible: root.browsing && !root.browsingFull
        library: library
        sound: sound
        texturesFolder: root.texturesFolder
        running: root.shown && visible

        onOpenRequested: preset => root.openFromBrowser(preset)
        onPanelRequested: panel.open()
    }

    VisualizerView {
        id: view

        anchors.fill: parent
        focus: true
        visible: root.fullView
        sound: sound
        preset: library.path
        texturesFolder: root.texturesFolder
        // From the browser, at once: it is the one just chosen.
        transitionSeconds: root.browsing ? 0 : 3
        running: root.shown && visible

        onPresetFailed: (preset, message) => {
            library.markBroken(preset, message)
            if (!root.browsing)
                library.next()
        }

        Keys.onLeftPressed: root.browsing ? root.stepInBrowser(-1) : library.previous()
        Keys.onRightPressed: root.browsing ? root.stepInBrowser(1) : library.next()
        Keys.onUpPressed: library.toggleGood()
        Keys.onDownPressed: {
            if (!root.browsing) {
                library.turnOff()
                return
            }
            library.setOff(browser.current, true)
            root.stepInBrowser(1)
        }
        Keys.onReturnPressed: panel.open()
        Keys.onEnterPressed: panel.open()
        Keys.onMenuPressed: panel.open()
    }

    // What is shown, for a few seconds after it changes: nothing may stay still on the OLED.
    Column {
        id: caption

        function show(title, text) {
            captionTitle.text = title
            captionText.text = text
            opacity = 1
            hide.restart()
        }

        anchors.left: parent.left
        anchors.bottom: parent.bottom
        anchors.margins: root.height / 18
        width: root.width / 2
        spacing: root.height / 120
        opacity: 0

        Behavior on opacity {
            NumberAnimation {
                duration: 600
            }
        }

        Text {
            id: captionTitle

            width: parent.width
            color: "white"
            font.pixelSize: root.height / 30
            font.weight: Font.DemiBold
            elide: Text.ElideRight
            style: Text.Raised
            styleColor: "#80000000"
        }

        Text {
            id: captionText

            width: parent.width
            visible: text.length > 0
            color: "#d0ffffff"
            font.pixelSize: root.height / 48
            elide: Text.ElideRight
            style: Text.Raised
            styleColor: "#80000000"
        }

        // While going through everything: what the keys do.
        Text {
            width: parent.width
            visible: library.mode === PresetLibrary.Mode.All || root.browsing
            color: "#a0ffffff"
            font.pixelSize: root.height / 60
            text: root.browsing ? qsTr("↑ good   ↓ off   ← → previous, next   Back: all of them")
                                : qsTr("↑ good   ↓ off   ← → previous, next   OK more")
            style: Text.Raised
            styleColor: "#80000000"
        }

        Timer {
            id: hide

            interval: 6000
            onTriggered: caption.opacity = 0
        }
    }

    // OK: which presets are shown, and turning the last one off undone.
    Rectangle {
        id: panel

        property bool isOpen: false
        property int selected: 0
        readonly property var items: {
            library.revision
            const list = []
            if (root.browsing && !root.browsingFull) {
                const preset = browser.current
                const mark = library.markOf(preset)
                list.push({ text: qsTr("Open full screen"), act: () => root.openFromBrowser(preset) })
                list.push({
                    text: mark === PresetLibrary.Mark.Good ? qsTr("Not good any more") : qsTr("Good"),
                    act: () => browser.toggleGood()
                })
                list.push({
                    text: mark === PresetLibrary.Mark.Off ? qsTr("Turn it on again") : qsTr("Turn it off"),
                    act: () => browser.toggleOff()
                })
                const next = browser.folderStart(1)
                if (next !== browser.selected)
                    list.push({ text: qsTr("Next folder: %1").arg(browser.folderName(next)), act: () => browser.stepFolder(1) })
                const before = browser.folderStart(-1)
                if (before !== browser.selected)
                    list.push({ text: qsTr("Back to: %1").arg(browser.folderName(before)), act: () => browser.stepFolder(-1) })
                list.push({ text: qsTr("Leave the browser"), act: () => root.leaveBrowser() })
                return list
            }
            if (root.browsing) {
                list.push({ text: qsTr("Back to all of them"), act: () => root.backToGrid() })
                list.push({ text: qsTr("Leave the browser"), act: () => root.leaveBrowser() })
                return list
            }
            list.push({
                text: qsTr("Browse them all, 16 at a time (%1)").arg(library.everythingCount),
                act: () => root.browse()
            })
            if (library.mode === PresetLibrary.Mode.All) {
                list.push({
                    text: library.goodCount > 0 ? qsTr("Show the good ones (%1)").arg(library.goodCount)
                                                : qsTr("No good ones yet: ↑ marks one"),
                    act: () => {
                        if (library.goodCount > 0)
                            library.mode = PresetLibrary.Mode.Good
                    }
                })
            } else {
                list.push({
                    text: qsTr("Show everything (%1)").arg(library.everythingCount),
                    act: () => library.mode = PresetLibrary.Mode.All
                })
            }
            if (library.lastOffName.length > 0)
                list.push({ text: qsTr("Turn %1 on again").arg(library.lastOffName), act: () => library.undoOff() })
            return list
        }

        function open() {
            selected = 0
            isOpen = true
            forceActiveFocus()
            idle.restart()
        }

        function close() {
            isOpen = false
            if (root.browsing && !root.browsingFull)
                browser.forceActiveFocus()
            else
                view.forceActiveFocus()
        }

        anchors.right: parent.right
        anchors.bottom: parent.bottom
        anchors.margins: root.height / 18
        width: root.width * 0.4
        height: panelColumn.height + 2 * radius
        radius: root.height / 60
        color: "#d0101418"
        opacity: isOpen ? 1 : 0
        visible: opacity > 0

        Behavior on opacity {
            NumberAnimation {
                duration: 200
            }
        }

        Column {
            id: panelColumn

            anchors.left: parent.left
            anchors.right: parent.right
            anchors.verticalCenter: parent.verticalCenter
            anchors.margins: panel.radius

            Text {
                width: parent.width
                color: "#a0ffffff"
                font.pixelSize: root.height / 54
                text: root.browsing ? (root.browsingFull ? library.name : browser.folderName(browser.selected))
                      : library.mode === PresetLibrary.Mode.Good
                      ? qsTr("Showing the good ones, changing with the song")
                      : qsTr("Showing everything, changed by hand")
                elide: Text.ElideRight
                bottomPadding: root.height / 90
            }

            Repeater {
                model: panel.items

                Rectangle {
                    id: item

                    required property var modelData
                    required property int index

                    width: parent.width
                    height: itemText.height * 1.6
                    radius: height / 4
                    color: index === panel.selected ? "#30ffffff" : "transparent"

                    Text {
                        id: itemText

                        anchors.verticalCenter: parent.verticalCenter
                        anchors.left: parent.left
                        anchors.right: parent.right
                        anchors.leftMargin: parent.radius
                        anchors.rightMargin: parent.radius
                        color: "white"
                        font.pixelSize: root.height / 42
                        text: item.modelData.text
                        elide: Text.ElideRight
                    }
                }
            }
        }

        Keys.onUpPressed: {
            selected = Math.max(0, selected - 1)
            idle.restart()
        }
        Keys.onDownPressed: {
            selected = Math.min(items.length - 1, selected + 1)
            idle.restart()
        }
        Keys.onReturnPressed: activate()
        Keys.onEnterPressed: activate()
        Keys.onMenuPressed: close()
        Keys.onLeftPressed: close()
        Keys.onRightPressed: close()

        function activate() {
            const item = items[selected]
            close()
            if (item)
                item.act()
        }

        // Left alone, it goes: nothing may stay still on the OLED.
        Timer {
            id: idle

            interval: 10 * 1000
            onTriggered: panel.close()
        }
    }

    OnScreen {
        id: onScreen

        window: root
    }

    ShellClient {
        id: shell

        window: root
        onBackPressed: {
            if (panel.isOpen)
                panel.close()
            else if (root.browsingFull)
                root.backToGrid()
            else if (root.browsing)
                root.leaveBrowser()
            else
                shell.leave()
        }
    }

    GamepadInput {
        window: root
        enabled: root.shown && root.active

        // Y: good, X: off (or on again), wherever the browser is.
        onYPressed: {
            if (panel.isOpen || !root.browsing)
                return
            if (root.browsingFull)
                library.toggleGood()
            else
                browser.toggleGood()
        }
        onXPressed: {
            if (panel.isOpen || !root.browsing)
                return
            browser.toggleOff()
        }
        // LB, RB: the folder before, the next one.
        onShoulderPressed: direction => {
            if (panel.isOpen || !root.browsing || root.browsingFull)
                return
            browser.stepFolder(direction)
        }
    }

    // The key that got us on screen is still down: its repeats and release aren't ours.
    FreshKeys {
        window: root
        armed: root.shown
    }
}
