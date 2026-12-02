pragma ComponentBehavior: Bound

import QtQuick
import TvShell.Weather
import QtQuick.Shapes

// Temperature with its 80 % band (10th to 90th percentile): red above 0 °C, blue below. Its
// axis covers all places (the graph's peers), so switching between them compares directly.
GraphPanel {
    id: panel

    title: qsTr("Temperature")

    readonly property var range: {
        const e = graph.extentAcross(["temperature", "temperatureLow", "temperatureHigh"])
        return graph.scale(e.low - 1, e.high + 1, 7)
    }
    readonly property var linePoints: graph.line("temperature", grid.yAt)
    readonly property var bandPoints: graph.band(i => grid.yAt(graph.series.temperatureLow[i]),
                                                 i => grid.yAt(graph.series.temperatureHigh[i]))
    readonly property real zeroY: Math.max(0, Math.min(height, grid.yAt(0)))

    component Curve: Shape {
        id: curve

        property color color

        width: panel.width
        height: panel.height
        preferredRendererType: Shape.CurveRenderer

        ShapePath {
            fillColor: Qt.alpha(curve.color, 0.22)
            strokeColor: "transparent"
            PathPolyline { path: panel.bandPoints }
        }

        ShapePath {
            fillColor: "transparent"
            strokeColor: curve.color
            strokeWidth: 4
            joinStyle: ShapePath.RoundJoin
            capStyle: ShapePath.RoundCap
            PathPolyline { path: panel.linePoints }
        }
    }

    GraphGrid {
        id: grid

        anchors.fill: parent
        graph: panel.graph
        low: panel.range.low
        high: panel.range.high
        step: panel.range.step
        suffix: "°"
        emphasis: 0
    }

    Item {
        width: panel.width
        height: panel.zeroY
        clip: true

        Curve { color: "#ef5350" }
    }

    Item {
        y: panel.zeroY
        width: panel.width
        height: panel.height - panel.zeroY
        clip: true

        Curve {
            y: -panel.zeroY
            color: "#42a5f5"
        }
    }
}
