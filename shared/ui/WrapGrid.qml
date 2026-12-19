import QtQuick
import TvShared.Input

// A GridView whose arrow keys move like a wrapping list of rows: Left and Right continue into
// the neighbouring row (without wrapping the whole grid) and set an intended column; Up and
// Down aim for that column, clamping to a shorter last row instead of stopping or leaving the
// grid early. Keys past the first row, last row, first item or last item stay unaccepted for
// KeyNavigation or the enclosing page.
GridView {
    id: grid

    Nav.container: true

    // A key moved the selection to `index` (not a model change or programmatic jump).
    signal navigated(int index)

    // Columns per row, matching GridView's own layout.
    readonly property int columnCount: cellWidth > 0 ? Math.max(1, Math.floor(width / cellWidth)) : 1
    // The column Up and Down aim for.
    property int intendedColumn: 0
    property bool _verticalMove: false

    keyNavigationEnabled: false
    keyNavigationWraps: false
    KeyNavigation.priority: KeyNavigation.AfterItem

    function _syncColumn() {
        intendedColumn = currentIndex >= 0 ? currentIndex % columnCount : 0
    }

    onCurrentIndexChanged: if (!_verticalMove) _syncColumn()
    onColumnCountChanged: _syncColumn()

    function _moveColumn(direction, event) {
        if (count <= 0) {
            event.accepted = false
            return
        }
        const from = currentIndex < 0 ? 0 : currentIndex
        const next = from + direction
        if (next < 0 || next >= count) {
            event.accepted = false
            return
        }
        currentIndex = next
        intendedColumn = next % columnCount
        event.accepted = true
        navigated(next)
    }

    function _moveRow(direction, event) {
        if (count <= 0) {
            event.accepted = false
            return
        }
        const cols = columnCount
        const from = currentIndex < 0 ? 0 : currentIndex
        const row = Math.floor(from / cols)
        const lastRow = Math.floor((count - 1) / cols)
        const nextRow = row + direction
        if (nextRow < 0 || nextRow > lastRow) {
            event.accepted = false
            return
        }
        const rowStart = nextRow * cols
        const rowEnd = Math.min(count - 1, rowStart + cols - 1)
        const next = Math.min(rowStart + intendedColumn, rowEnd)
        _verticalMove = true
        currentIndex = next
        _verticalMove = false
        event.accepted = true
        navigated(next)
    }

    Keys.onLeftPressed: event => _moveColumn(-1, event)
    Keys.onRightPressed: event => _moveColumn(1, event)
    Keys.onUpPressed: event => _moveRow(-1, event)
    Keys.onDownPressed: event => _moveRow(1, event)
}
