pragma ComponentBehavior: Bound

import QtQuick
import TvShell.Weather

// Precipitation per stretch (an hour, later 6 hours): the expected amount, and lighter
// behind it the most that is likely.
GraphPanel {
    id: panel

    title: qsTr("Precipitation")

    readonly property var bars: {
        const out = []
        const p = graph.periods
        if (!graph.hasData || p.start === undefined)
            return out
        for (let i = 0; i < p.start.length; ++i) {
            const from = Math.max(p.start[i], graph.start)
            const to = Math.min(p.start[i] + p.hours[i] * graph.hour, graph.end)
            if (to <= from)
                continue
            out.push({ from: from, to: to, amount: p.precipitation[i], max: p.precipitationMax[i] })
        }
        return out
    }
    readonly property var range: {
        let high = 0
        for (const bar of bars)
            high = Math.max(high, isNaN(bar.max) ? bar.amount : bar.max)
        return graph.scale(0, Math.max(2, high), 4)
    }

    GraphGrid {
        id: grid

        anchors.fill: parent
        graph: panel.graph
        low: panel.range.low
        high: panel.range.high
        step: panel.range.step
        suffix: " mm"
    }

    Repeater {
        model: panel.bars

        delegate: Item {
            id: bar

            required property var modelData

            x: panel.graph.xAt(bar.modelData.from) + 1
            width: Math.max(1, panel.graph.xAt(bar.modelData.to) - panel.graph.xAt(bar.modelData.from) - 2)
            height: panel.height

            Rectangle {
                y: grid.yAt(isNaN(bar.modelData.max) ? 0 : bar.modelData.max)
                width: parent.width
                height: grid.yAt(0) - y
                color: Qt.alpha("#1e88e5", 0.35)
            }

            Rectangle {
                y: grid.yAt(isNaN(bar.modelData.amount) ? 0 : bar.modelData.amount)
                width: parent.width
                height: grid.yAt(0) - y
                color: "#1e88e5"
            }
        }
    }
}
