pragma ComponentBehavior: Bound

import QtQuick
import TvShell.Weather

// One panel of the forecast graph: a frame of its own with its name written upwards on the
// left, the day lines (and fainter ones at 06, 12 and 18 in the detailed days) and the line
// for now. What the panel draws goes inside, in the
// graph's coordinates (the frame spans the graph's full width).
Rectangle {
    id: panel

    required property ForecastGraph graph
    property string title
    default property alias content: plot.data

    radius: 10
    color: "#161d22"

    Text {
        // Upwards, centred in the strip left of the axis labels.
        x: (panel.graph.titleStrip - width) / 2
        y: (panel.height - height) / 2
        rotation: -90
        color: "#b0bec5"
        font.pixelSize: panel.graph.labelSize
        font.bold: true
        text: panel.title
    }

    // 06, 12 and 18 o'clock in the detailed days, fainter than the midnights.
    Repeater {
        model: panel.graph.hasData ? panel.graph.dayHours : []

        delegate: Rectangle {
            required property var modelData

            x: panel.graph.xAt(modelData.time) - 1
            width: 2
            height: panel.height
            color: "#1f282d"
        }
    }

    // Midnights.
    Repeater {
        model: panel.graph.hasData ? panel.graph.days.slice(1) : []

        delegate: Rectangle {
            required property var modelData

            x: panel.graph.xAt(modelData.from) - 1
            width: 2
            height: panel.height
            color: "#2c3a41"
        }
    }

    Item {
        id: plot

        anchors.fill: parent
    }

    Rectangle {
        x: panel.graph.xAt(panel.graph.now) - 1.5
        width: 3
        height: panel.height
        color: "#4fc3f7"
        visible: panel.graph.now >= panel.graph.start && panel.graph.now <= panel.graph.end
    }
}
