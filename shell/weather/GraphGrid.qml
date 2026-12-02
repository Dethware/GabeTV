pragma ComponentBehavior: Bound

import QtQuick
import TvShell.Weather

// A panel's horizontal grid: a line every `step` from `low` to `high`, labelled in the
// graph's gutter ("4°", "2 mm"). Values map to the panel's height bottom up, as yAt() does,
// inset by half a label at either end so the labels of neighbouring panels don't touch.
Item {
    id: grid

    required property ForecastGraph graph
    property real low: 0
    property real high: 1
    property real step: 1
    property string suffix
    // The line that stands out (0 °C); NaN for none.
    property real emphasis: NaN

    readonly property real inset: graph.labelSize * 0.6

    function yAt(value) {
        return height - inset - (value - low) / Math.max(1e-9, high - low) * (height - 2 * inset)
    }

    Repeater {
        model: {
            const out = []
            for (let v = grid.low; v <= grid.high + 1e-9; v += grid.step)
                out.push(Math.round(v * 100) / 100)
            return out
        }

        delegate: Item {
            id: tick

            required property real modelData

            width: grid.width
            height: 0
            y: grid.yAt(modelData)

            Rectangle {
                x: grid.graph.gutter
                width: parent.width - x
                height: tick.modelData === grid.emphasis ? 3 : 2
                anchors.verticalCenter: parent.verticalCenter
                color: tick.modelData === grid.emphasis ? "#546e7a" : grid.graph.gridColor
            }

            Text {
                x: grid.graph.gutter - 16 - width
                anchors.verticalCenter: parent.verticalCenter
                color: grid.graph.labelColor
                font.pixelSize: grid.graph.labelSize
                text: String(tick.modelData).replace("-", "−") + grid.suffix
            }
        }
    }
}
