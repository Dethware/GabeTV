pragma ComponentBehavior: Bound

import QtQuick
import TvShell.Weather
import QtQuick.Shapes

// Wind speed with its 80 % band, and under it arrows that point where the wind blows, at
// the same times as the symbols.
GraphPanel {
    id: panel

    title: qsTr("Wind")

    readonly property real arrowRow: 44
    readonly property var range: {
        const e = graph.extent(["wind", "windHigh"])
        return graph.scale(0, Math.max(6, e.high + 1), 5)
    }

    GraphGrid {
        id: grid

        width: parent.width
        height: parent.height - panel.arrowRow
        graph: panel.graph
        low: panel.range.low
        high: panel.range.high
        step: panel.range.step
        suffix: " m/s"
    }

    Shape {
        width: grid.width
        height: grid.height
        preferredRendererType: Shape.CurveRenderer

        ShapePath {
            fillColor: Qt.alpha("#ab47bc", 0.22)
            strokeColor: "transparent"
            PathPolyline {
                path: panel.graph.band(i => grid.yAt(panel.graph.series.windLow[i]),
                                       i => grid.yAt(panel.graph.series.windHigh[i]))
            }
        }

        ShapePath {
            fillColor: "transparent"
            strokeColor: "#ba68c8"
            strokeWidth: 4
            joinStyle: ShapePath.RoundJoin
            capStyle: ShapePath.RoundCap
            PathPolyline { path: panel.graph.line("wind", grid.yAt) }
        }
    }

    Repeater {
        model: panel.graph.marks

        delegate: Shape {
            id: arrow

            required property var modelData

            readonly property real size: Math.min(32, panel.graph.markSize * 0.7)

            x: panel.graph.xAt(modelData.time) - size / 2
            y: grid.height + (panel.arrowRow - size) / 2
            width: size
            height: size
            // The wind comes from windFrom; the arrow points the other way (0 = up, north).
            rotation: panel.graph.valueAt("windFrom", modelData.time) + 180
            preferredRendererType: Shape.CurveRenderer

            ShapePath {
                fillColor: "#cfd8dc"
                strokeColor: "transparent"
                startX: arrow.size * 0.5; startY: 0
                PathLine { x: arrow.size * 0.85; y: arrow.size * 0.45 }
                PathLine { x: arrow.size * 0.6; y: arrow.size * 0.45 }
                PathLine { x: arrow.size * 0.6; y: arrow.size }
                PathLine { x: arrow.size * 0.4; y: arrow.size }
                PathLine { x: arrow.size * 0.4; y: arrow.size * 0.45 }
                PathLine { x: arrow.size * 0.15; y: arrow.size * 0.45 }
                PathLine { x: arrow.size * 0.5; y: 0 }
            }
        }
    }
}
