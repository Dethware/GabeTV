pragma ComponentBehavior: Bound

import QtQuick
import Visualizer

// Every preset, 16 at a time, each running live (DEVELOPMENT.md, "The browser"). The d-pad
// moves the selection, page after page; OK opens it full screen, OK held or Menu the panel.
// Places stay put while it is open: the order is taken when it opens.
FocusScope {
    id: browser

    required property PresetLibrary library
    required property SoundCapture sound
    required property string texturesFolder
    // Drawing: false holds the last frames (not on screen, or the full view over it).
    property bool running: true

    readonly property int columns: 4
    readonly property int rows: 4
    readonly property int perPage: columns * rows

    // Paths under the presets folder, as the library names them.
    property var order: []
    property int selected: 0
    readonly property int page: Math.floor(selected / perPage)
    readonly property int pages: Math.ceil(order.length / perPage)
    readonly property string current: order.length > 0 ? order[selected] : ""

    // OK: the selected one, full screen.
    signal openRequested(string preset)
    // OK held or Menu.
    signal panelRequested()

    function start() {
        const previous = current
        order = library.browseOrder()
        const found = order.indexOf(previous)
        selected = found >= 0 ? found : Math.min(selected, Math.max(0, order.length - 1))
        poke()
    }

    function select(index) {
        selected = Math.max(0, Math.min(order.length - 1, index))
        poke()
    }

    function step(delta) {
        select(selected + delta)
    }

    function folderOf(preset) {
        return preset.substring(0, preset.lastIndexOf("/"))
    }

    // The first preset of the next folder (+1), or of this folder or the one before (-1).
    function folderStart(direction) {
        if (order.length === 0)
            return 0
        const here = folderOf(order[selected])
        let index = selected
        if (direction > 0) {
            while (index < order.length && folderOf(order[index]) === here)
                ++index
            return index < order.length ? index : selected
        }
        while (index > 0 && folderOf(order[index - 1]) === here)
            --index
        if (index < selected)
            return index
        if (index === 0)
            return 0
        const before = folderOf(order[index - 1])
        while (index > 0 && folderOf(order[index - 1]) === before)
            --index
        return index
    }

    function stepFolder(direction) {
        select(folderStart(direction))
    }

    function folderName(index) {
        return index >= 0 && index < order.length ? library.groupOf(order[index]) : ""
    }

    function toggleGood() {
        library.toggleGoodOf(current)
        poke()
    }

    function toggleOff() {
        library.setOff(current, library.markOf(current) !== PresetLibrary.Mark.Off)
        poke()
    }

    // A key: the names and the selection show again.
    function poke() {
        labels.shown = true
        labelsTimer.restart()
    }

    Grid {
        id: grid

        anchors.fill: parent
        columns: browser.columns
        spacing: Math.round(browser.height / 200)

        readonly property real cellWidth: (width - (columns - 1) * spacing) / columns
        readonly property real cellHeight: (height - (browser.rows - 1) * spacing) / browser.rows

        Repeater {
            model: browser.perPage

            Item {
                id: cell

                required property int index
                readonly property int place: browser.page * browser.perPage + index
                readonly property string preset: place < browser.order.length ? browser.order[place] : ""
                readonly property int mark: {
                    browser.library.revision
                    return browser.library.markOf(preset)
                }
                readonly property bool isSelected: place === browser.selected

                width: grid.cellWidth
                height: grid.cellHeight

                VisualizerView {
                    anchors.fill: parent
                    visible: cell.preset.length > 0
                    sound: browser.sound
                    texturesFolder: browser.texturesFolder
                    preset: browser.library.pathOf(cell.preset)
                    transitionSeconds: 0
                    running: browser.running && visible
                    // Turned off: still here until the browser opens again, but dim.
                    opacity: cell.mark === PresetLibrary.Mark.Off || cell.mark === PresetLibrary.Mark.Broken ? 0.2 : 1

                    onPresetFailed: (preset, message) => browser.library.markBroken(preset, message)
                }

                // Its name and marks, while the browser is used: nothing may stay still on
                // the OLED.
                Column {
                    anchors.left: parent.left
                    anchors.right: parent.right
                    anchors.bottom: parent.bottom
                    anchors.margins: browser.height / 90
                    opacity: labels.shown ? 1 : 0
                    visible: cell.preset.length > 0

                    Behavior on opacity {
                        NumberAnimation {
                            duration: 600
                        }
                    }

                    Text {
                        width: parent.width
                        color: "white"
                        font.pixelSize: browser.height / 70
                        font.weight: cell.isSelected ? Font.DemiBold : Font.Normal
                        text: browser.library.nameOf(cell.preset)
                        elide: Text.ElideRight
                        style: Text.Raised
                        styleColor: "#c0000000"
                    }

                    Text {
                        width: parent.width
                        visible: text.length > 0
                        color: cell.mark === PresetLibrary.Mark.Good ? "#ffe680" : "#c0ffffff"
                        font.pixelSize: browser.height / 90
                        text: {
                            const parts = []
                            if (cell.mark === PresetLibrary.Mark.Good)
                                parts.push(qsTr("★ good"))
                            else if (cell.mark === PresetLibrary.Mark.Off)
                                parts.push(qsTr("off"))
                            else if (cell.mark === PresetLibrary.Mark.Broken)
                                parts.push(qsTr("broken"))
                            const doubt = browser.library.doubtOf(cell.preset)
                            if (doubt === "flashing")
                                parts.push(qsTr("flashes"))
                            else if (doubt === "problems")
                                parts.push(qsTr("parts replaced"))
                            return parts.join(" · ")
                        }
                        elide: Text.ElideRight
                        style: Text.Raised
                        styleColor: "#c0000000"
                    }
                }

                Rectangle {
                    anchors.fill: parent
                    visible: cell.isSelected
                    color: "transparent"
                    border.color: "white"
                    border.width: Math.max(2, browser.height / 300)
                    opacity: labels.shown ? 1 : 0

                    Behavior on opacity {
                        NumberAnimation {
                            duration: 600
                        }
                    }
                }
            }
        }
    }

    // Where we are: the folder, the place in it all.
    Text {
        id: labels

        property bool shown: true

        anchors.top: parent.top
        anchors.left: parent.left
        anchors.margins: browser.height / 60
        color: "white"
        font.pixelSize: browser.height / 50
        font.weight: Font.DemiBold
        text: qsTr("%1   ·   %2 of %3").arg(browser.folderName(browser.selected)).arg(browser.selected + 1).arg(browser.order.length)
        style: Text.Raised
        styleColor: "#c0000000"
        opacity: shown ? 1 : 0

        Behavior on opacity {
            NumberAnimation {
                duration: 600
            }
        }

        Timer {
            id: labelsTimer

            interval: 8000
            onTriggered: labels.shown = false
        }
    }

    // OK pressed and let go: open; held: the panel.
    Timer {
        id: hold

        interval: 600
        onTriggered: browser.panelRequested()
    }

    Keys.onLeftPressed: step(-1)
    Keys.onRightPressed: step(1)
    Keys.onUpPressed: step(-columns)
    Keys.onDownPressed: step(columns)
    Keys.onMenuPressed: panelRequested()
    Keys.onPressed: event => {
        if (event.key !== Qt.Key_Return && event.key !== Qt.Key_Enter)
            return
        event.accepted = true
        if (!event.isAutoRepeat) {
            hold.restart()
            poke()
        }
    }
    Keys.onReleased: event => {
        if (event.key !== Qt.Key_Return && event.key !== Qt.Key_Enter)
            return
        event.accepted = true
        if (event.isAutoRepeat || !hold.running)
            return
        hold.stop()
        if (current.length > 0)
            openRequested(current)
    }
}
