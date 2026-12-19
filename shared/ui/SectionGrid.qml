pragma ComponentBehavior: Bound

import QtQuick
import TvShared.Input

// A wrapping list of rows with optional section headings: `sections` is a list of
// { heading, items } (a section without a heading shows no heading row).
//
// Moving between rows keeps an intended column: Left and Right set it, Up and Down go to it
// or, in a shorter row, as close to it as the row reaches. So going down through a short row
// and on into a full one lands in the column you started from. Left and Right continue into
// the neighbouring row, across section headings too. Keys past the first row, last row, first
// item or last item stay unaccepted for KeyNavigation or the enclosing page.
FocusScope {
    id: grid

    Nav.container: true

    // [{ heading: "...", items: [...] }, ...]; heading may be omitted or empty.
    property var sections: []
    property int columns: 1
    required property real cardWidth
    required property real cardHeight
    property real gap: 0
    property real headingHeight: 72
    // Property name on each item used to keep selection across refreshes or column changes.
    property string keyRole: "id"
    required property Component delegate

    // A key moved the selection to `item`.
    signal navigated(var item)

    KeyNavigation.priority: KeyNavigation.AfterItem

    // What the ListView shows: { heading: "..." } or { items: [...] }, top to bottom.
    readonly property var rows: {
        const result = []
        const cols = Math.max(1, columns)
        for (const section of sections) {
            if (!section.items || section.items.length === 0)
                continue
            if (section.heading)
                result.push({ heading: section.heading })
            for (let i = 0; i < section.items.length; i += cols)
                result.push({ items: section.items.slice(i, i + cols) })
        }
        return result
    }

    // The selected item: its row (an index into rows) and its column in that row.
    property int row: -1
    property int column: 0
    // The column Up and Down aim for.
    property int intendedColumn: 0
    // The selected item's key (if keyRole is present), to find it again when rows rebuild.
    property var selectedKey: undefined
    property var selectedItem: null

    readonly property var current: row >= 0 && row < rows.length && rows[row].items
                                   ? rows[row].items[Math.min(column, rows[row].items.length - 1)] : null
    // The delegate Item for the selected cell. Delegates compare themselves against this instead
    // of comparing `modelData` with `current`, because ListView/Repeater round-trip JS objects
    // through QVariant so `modelData === current` is always false.
    readonly property Item currentItem: list.currentItem ? list.currentItem.currentTile : null

    function _keyOf(item) {
        if (item && keyRole.length > 0 && item[keyRole] !== undefined)
            return item[keyRole]
        return undefined
    }

    function select(newRow, newColumn) {
        row = newRow
        column = newColumn
        const item = current
        selectedItem = item
        selectedKey = _keyOf(item)
        list.currentIndex = row
    }

    // SpatialNav hooks: current tile on exit, visible tiles on entry, and focusing a tile.
    function currentNavItem() {
        return currentItem
    }

    function navCandidates() {
        const result = []
        for (let r = 0; r < rows.length; ++r) {
            if (!rows[r].items)
                continue
            const rowItem = list.itemAtIndex(r)
            if (!rowItem)
                continue
            for (let c = 0; c < rows[r].items.length; ++c) {
                const tile = rowItem.tileAt(c)
                if (tile)
                    result.push({ item: tile, row: r, column: c })
            }
        }
        return result
    }

    function navFocus(newRow, newColumn) {
        select(newRow, newColumn)
        intendedColumn = newColumn
        list.forceActiveFocus()
    }

    // The next row of items in a direction (+1 down, -1 up), or -1.
    function itemRow(from, direction) {
        for (let i = from + direction; i >= 0 && i < rows.length; i += direction) {
            if (rows[i].items)
                return i
        }
        return -1
    }

    function moveRow(direction) {
        const next = itemRow(row, direction)
        if (next < 0)
            return false
        select(next, Math.min(intendedColumn, rows[next].items.length - 1))
        navigated(current)
        return true
    }

    // Left and Right. Past a row's end they carry on in the next row (its first item), and
    // before its start in the previous one (its last), across section headings too.
    function moveColumn(direction) {
        if (!current)
            return false
        let nextRow = row
        let next = column + direction
        if (next < 0 || next >= rows[row].items.length) {
            nextRow = itemRow(row, direction)
            if (nextRow < 0)
                return false
            next = direction > 0 ? 0 : rows[nextRow].items.length - 1
        }
        select(nextRow, next)
        intendedColumn = next
        navigated(current)
        return true
    }

    function syncSelection() {
        // Stay on the same item if it is still there; otherwise the first one.
        if (selectedKey !== undefined || selectedItem !== null) {
            for (let i = 0; i < rows.length; ++i) {
                if (!rows[i].items)
                    continue
                const index = rows[i].items.findIndex(item =>
                    selectedKey !== undefined ? _keyOf(item) === selectedKey : item === selectedItem)
                if (index >= 0) {
                    select(i, index)
                    intendedColumn = index
                    return
                }
            }
        }
        const first = itemRow(-1, 1)
        select(first, 0)
        intendedColumn = 0
    }

    onRowsChanged: syncSelection()
    Component.onCompleted: if (row < 0 && rows.length > 0) syncSelection()

    ListView {
        id: list

        anchors.fill: parent
        focus: true
        clip: true
        model: grid.rows
        // Keys are handled here, not by the list (its rows aren't the things selected).
        keyNavigationEnabled: false
        highlightMoveDuration: 120
        // Room above the current row, so a section's heading shows with its first row.
        highlightRangeMode: ListView.ApplyRange
        preferredHighlightBegin: grid.headingHeight
        preferredHighlightEnd: height

        // Replacing `model` resets ListView's currentIndex to 0 after onRowsChanged ran select().
        onCurrentIndexChanged: if (grid.row >= -1 && grid.row < count && currentIndex !== grid.row) currentIndex = grid.row
        onCountChanged: if (grid.row >= -1 && grid.row < count && currentIndex !== grid.row) currentIndex = grid.row

        delegate: Item {
            id: rowItem

            required property var modelData
            required property int index

            readonly property bool isHeading: modelData.heading !== undefined
            readonly property Item currentTile: !isHeading && index === grid.row && tileRepeater.count > 0
                ? tileRepeater.itemAt(Math.min(grid.column, tileRepeater.count - 1)) : null

            function tileAt(col) {
                return tileRepeater.itemAt(col)
            }

            width: ListView.view.width
            height: isHeading ? grid.headingHeight : grid.cardHeight + grid.gap

            Text {
                id: heading

                anchors.left: parent.left
                anchors.leftMargin: 16
                anchors.verticalCenter: parent.verticalCenter
                visible: rowItem.isHeading
                color: Theme.text
                font.pixelSize: 36
                text: rowItem.isHeading ? rowItem.modelData.heading : ""
            }

            Rectangle {
                anchors.left: heading.right
                anchors.right: parent.right
                anchors.leftMargin: 24
                anchors.verticalCenter: parent.verticalCenter
                height: 2
                visible: rowItem.isHeading
                color: "#2a343d"
            }

            Row {
                visible: !rowItem.isHeading
                spacing: grid.gap

                Repeater {
                    id: tileRepeater

                    model: rowItem.isHeading ? [] : rowItem.modelData.items
                    delegate: grid.delegate
                }
            }
        }

        Keys.onLeftPressed: event => { event.accepted = grid.moveColumn(-1) }
        Keys.onRightPressed: event => { event.accepted = grid.moveColumn(1) }
        Keys.onDownPressed: event => { event.accepted = grid.moveRow(1) }
        Keys.onUpPressed: event => { event.accepted = grid.moveRow(-1) }
    }
}
