pragma ComponentBehavior: Bound

import QtQuick
import QtQuick.Shapes
import TvShell.Weather

// Clouds and fog in one row, as yr.no draws them: a stack around the row's middle, high
// clouds on top of middle on top of low on top of fog, each layer as thick as it covers the
// sky (all four at 100 % fill the row). Each layer has its own hatching; fog is drawn in
// dashes. A legend underneath.
GraphPanel {
    id: panel

    title: qsTr("Clouds")

    readonly property real legendHeight: 36
    // During the first layout the panel may have no proper size yet.
    readonly property real row: Math.max(0, Math.min(height, 400) - legendHeight - 12)
    readonly property real middle: 6 + row / 2

    readonly property var layers: [
        { name: qsTr("High"), series: "cloudsHigh", fill: "#1f282d", line: "#607d8b", width: 1.5, spacing: 6 },
        { name: qsTr("Middle"), series: "cloudsMedium", fill: "#2f3d44", line: "#a7b6be", width: 2, spacing: 8 },
        { name: qsTr("Low"), series: "cloudsLow", fill: "#56707c", line: "#f5f7f8", width: 3, spacing: 9 },
        { name: qsTr("Fog"), series: "fog", fill: "#1d2f31", line: "#80cbc4", width: 3, spacing: 8 }
    ]

    // Per time step, the five edges of the stack from the top: where high, middle, low and
    // fog begin, and the bottom.
    readonly property var edges: {
        const out = []
        const series = graph.series
        if (!graph.hasData)
            return out
        const unit = row / 400
        for (let i = 0; i < series.times.length; ++i) {
            const amounts = layers.map(layer => {
                const value = series[layer.series][i]
                return isNaN(value) ? 0 : value
            })
            const total = amounts.reduce((sum, value) => sum + value, 0)
            const step = [middle - total * unit / 2]
            for (const amount of amounts)
                step.push(step[step.length - 1] + amount * unit)
            out.push(step)
        }
        return out
    }

    // The edges from now on, sampled at every whole x of the plot: { first (x of index 0),
    // edges: five arrays of heights }. Hatching and dashes look heights up here.
    readonly property var profile: {
        const times = graph.series.times
        const out = { first: 0, edges: [[], [], [], [], []] }
        if (!graph.hasData || edges.length < 2)
            return out
        const points = []
        for (let i = 0; i < edges.length; ++i) {
            if (times[i] >= graph.start)
                points.push({ x: graph.xAt(times[i]), edges: edges[i] })
        }
        if (points.length < 2)
            return out
        out.first = Math.ceil(points[0].x)
        let i = 1
        for (let x = out.first; x <= points[points.length - 1].x; ++x) {
            while (i < points.length - 1 && points[i].x < x)
                ++i
            const a = points[i - 1]
            const b = points[i]
            const f = Math.min(1, Math.max(0, (x - a.x) / Math.max(1e-9, b.x - a.x)))
            for (let k = 0; k < 5; ++k)
                out.edges[k].push(a.edges[k] + f * (b.edges[k] - a.edges[k]))
        }
        return out
    }

    // Whether (x, y) lies in layer k (between edges k and k + 1, `margin` inside them).
    function inLayer(k, x, y, margin) {
        const index = Math.round(x) - profile.first
        if (index < 0 || index >= profile.edges[k].length)
            return false
        return y >= profile.edges[k][index] + margin && y <= profile.edges[k + 1][index] - margin
    }

    // A layer's hatching: lines rising to the right at 45°, cut where they leave the layer.
    function hatch(k) {
        const lines = []
        const count = profile.edges[k].length
        if (count < 2)
            return lines
        const bottom = middle + row / 2
        for (let x = profile.first - row; x < profile.first + count; x += layers[k].spacing) {
            let from = null
            let to = null
            for (let d = 0; d <= row; d += 2) {
                if (inLayer(k, x + d, bottom - d, 0)) {
                    if (from === null)
                        from = Qt.point(x + d, bottom - d)
                    to = Qt.point(x + d, bottom - d)
                }
            }
            if (from !== null && to.x - from.x >= 2)
                lines.push([from, to])
        }
        return lines
    }

    // Fog's dashes: short horizontal strokes in staggered rows, where the fog is.
    function dashes(k) {
        const lines = []
        const count = profile.edges[k].length
        if (count < 2)
            return lines
        const dash = 10
        const gap = 10
        let line = 0
        for (let y = middle - row / 2 + 4; y < middle + row / 2; y += layers[k].spacing, ++line) {
            for (let x = profile.first + (line % 2) * (dash + gap) / 2; x + dash < profile.first + count; x += dash + gap) {
                if (inLayer(k, x, y, 1) && inLayer(k, x + dash, y, 1))
                    lines.push([Qt.point(x, y), Qt.point(x + dash, y)])
            }
        }
        return lines
    }

    component Layer: Shape {
        id: layerShape

        required property int index

        readonly property var spec: panel.layers[index]
        readonly property bool fog: index === 3

        width: panel.width
        height: panel.height
        preferredRendererType: Shape.CurveRenderer

        ShapePath {
            fillColor: layerShape.spec.fill
            strokeColor: "transparent"
            PathPolyline {
                path: panel.graph.band(i => panel.edges[i][layerShape.index + 1], i => panel.edges[i][layerShape.index])
            }
        }

        ShapePath {
            fillColor: "transparent"
            strokeColor: layerShape.spec.line
            strokeWidth: layerShape.spec.width
            capStyle: ShapePath.RoundCap
            PathMultiline {
                paths: layerShape.fog ? panel.dashes(layerShape.index) : panel.hatch(layerShape.index)
            }
        }
    }

    Repeater {
        model: 4

        delegate: Layer {}
    }

    // The legend: a hatched swatch and the name of each layer.
    Row {
        x: panel.graph.gutter
        y: panel.height - panel.legendHeight
        height: panel.legendHeight
        spacing: 40

        Repeater {
            model: panel.layers

            delegate: Row {
                id: entry

                required property var modelData
                required property int index

                anchors.verticalCenter: parent.verticalCenter
                spacing: 10

                Rectangle {
                    anchors.verticalCenter: parent.verticalCenter
                    width: 28
                    height: 20
                    radius: 3
                    color: entry.modelData.fill
                    clip: true

                    Shape {
                        anchors.fill: parent
                        preferredRendererType: Shape.CurveRenderer

                        ShapePath {
                            fillColor: "transparent"
                            strokeColor: entry.modelData.line
                            strokeWidth: entry.modelData.width
                            capStyle: ShapePath.RoundCap
                            PathMultiline {
                                paths: entry.index === 3
                                       ? [[Qt.point(3, 6), Qt.point(12, 6)], [Qt.point(16, 14), Qt.point(25, 14)]]
                                       : [[Qt.point(-6, 20), Qt.point(14, 0)], [Qt.point(4, 20), Qt.point(24, 0)],
                                          [Qt.point(14, 20), Qt.point(34, 0)]]
                            }
                        }
                    }
                }

                Text {
                    anchors.verticalCenter: parent.verticalCenter
                    color: panel.graph.labelColor
                    font.pixelSize: panel.graph.labelSize
                    text: entry.modelData.name
                }
            }
        }
    }
}
