import QtQuick
import TvShell.Weather
import QtQuick.Shapes

// Relative humidity, from the lowest ten up to 100 %.
GraphPanel {
    id: panel

    title: qsTr("Humidity")

    readonly property var range: {
        const e = graph.extent(["humidity"])
        return graph.scale(Math.min(e.low, 90), 100, 5)
    }

    GraphGrid {
        id: grid

        anchors.fill: parent
        graph: panel.graph
        low: panel.range.low
        high: panel.range.high
        step: panel.range.step
        suffix: " %"
    }

    Shape {
        anchors.fill: parent
        preferredRendererType: Shape.CurveRenderer

        ShapePath {
            fillColor: "transparent"
            strokeColor: "#b0bec5"
            strokeWidth: 3
            joinStyle: ShapePath.RoundJoin
            capStyle: ShapePath.RoundCap
            PathPolyline { path: panel.graph.line("humidity", grid.yAt) }
        }
    }
}
