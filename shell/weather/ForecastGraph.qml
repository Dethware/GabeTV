pragma ComponentBehavior: Bound

import QtQuick
import TvShell.Weather

// A place's forecast as yr.no draws it, one panel under the other on a shared time axis:
// symbols, clouds, temperature, precipitation, wind and humidity. The time axis starts at
// this hour. The detailed days, whole days on one scale, take `splitFraction` of the width:
// the rest of today and tomorrow, and in the afternoon (from `afternoonHour`) the day after
// too; the remaining days (in 6-hour steps) take the rest. Each panel is framed on its own (GraphPanel), with day lines
// and a line for now; the day names run along the top.
Item {
    id: chart

    required property WeatherForecast forecast
    // All places shown in turn: the temperature axis is the same for all of them, so
    // switching between them compares at a glance.
    property list<WeatherForecast> peers
    property real splitFraction: 0.4
    property int afternoonHour: 12

    readonly property var series: forecast.series
    readonly property var periods: forecast.periods
    readonly property bool hasData: forecast.loaded && series.times !== undefined && series.times.length > 1

    // Moves on with the clock (checked every minute, so also right after a wake).
    property real now: Date.now()
    readonly property real hour: 3600 * 1000
    readonly property real start: hasData ? Math.max(series.times[0], Math.floor(now / hour) * hour) : 0
    // The local midnight where the detailed days end.
    readonly property real split: {
        const day = new Date(start)
        const days = day.getHours() >= afternoonHour ? 3 : 2
        day.setHours(0, 0, 0, 0)
        day.setDate(day.getDate() + days)
        return Math.min(day.getTime(), end)
    }
    readonly property real end: hasData ? series.times[series.times.length - 1] : 1

    // Left of the plot: each panel's name (written upwards), then its axis labels.
    readonly property real titleStrip: 44
    readonly property real gutter: titleStrip + 96
    readonly property real plotWidth: width - gutter

    readonly property color gridColor: "#263238"
    readonly property color labelColor: "#90a4ae"
    readonly property int labelSize: 22

    function xAt(t) {
        if (t <= split)
            return gutter + (t - start) / (split - start) * splitFraction * plotWidth
        return gutter + splitFraction * plotWidth + (t - split) / Math.max(1, end - split) * (1 - splitFraction) * plotWidth
    }

    // A series' value at any time, between its steps in a straight line.
    function valueAt(name, t) {
        const times = series.times
        const values = series[name]
        let i = 0
        while (i + 1 < times.length && times[i + 1] <= t)
            ++i
        if (i + 1 >= times.length || t <= times[i])
            return values[i]
        const f = (t - times[i]) / (times[i + 1] - times[i])
        return values[i] + f * (values[i + 1] - values[i])
    }

    // A series from now on, as points for a PathPolyline (missing values left out).
    function line(name, yAt) {
        const points = []
        if (!hasData)
            return points
        const times = series.times
        const values = series[name]
        for (let i = 0; i < times.length; ++i) {
            if (times[i] >= start && !isNaN(values[i]))
                points.push(Qt.point(xAt(times[i]), yAt(values[i])))
        }
        return points
    }

    // The area between two series (or two functions of the step), as a closed outline.
    function band(lower, upper) {
        const points = []
        if (!hasData)
            return points
        const times = series.times
        const top = []
        const bottom = []
        for (let i = 0; i < times.length; ++i) {
            if (times[i] < start)
                continue
            const low = lower(i)
            const high = upper(i)
            if (isNaN(low) || isNaN(high))
                continue
            top.push(Qt.point(xAt(times[i]), high))
            bottom.unshift(Qt.point(xAt(times[i]), low))
        }
        if (top.length === 0)
            return points
        return top.concat(bottom, [top[0]])
    }

    // The smallest and largest of some series from now on.
    function extent(names) {
        let low = Infinity
        let high = -Infinity
        if (!hasData)
            return { low: 0, high: 1 }
        const times = series.times
        for (const name of names) {
            const values = series[name]
            for (let i = 0; i < times.length; ++i) {
                if (times[i] < start || isNaN(values[i]))
                    continue
                low = Math.min(low, values[i])
                high = Math.max(high, values[i])
            }
        }
        return isFinite(low) ? { low: low, high: high } : { low: 0, high: 1 }
    }

    // The same over all peers (or just this place without them), from now on.
    function extentAcross(names) {
        let low = Infinity
        let high = -Infinity
        const all = peers.length > 0 ? peers : [forecast]
        for (const peer of all) {
            const peerSeries = peer.series
            const times = peerSeries.times
            if (times === undefined)
                continue
            for (const name of names) {
                const values = peerSeries[name]
                for (let i = 0; i < times.length; ++i) {
                    if (times[i] < start || isNaN(values[i]))
                        continue
                    low = Math.min(low, values[i])
                    high = Math.max(high, values[i])
                }
            }
        }
        return isFinite(low) ? { low: low, high: high } : { low: 0, high: 1 }
    }

    // A range for a panel with at most `lines` grid lines on round values, holding low and high.
    function scale(low, high, lines) {
        for (const step of [0.5, 1, 2, 4, 5, 10, 20, 25, 50]) {
            const from = Math.floor(low / step) * step
            const to = Math.ceil(high / step) * step
            if ((to - from) / step + 1 <= lines)
                return { low: from, high: Math.max(to, from + step), step: step }
        }
        return { low: low, high: high, step: high - low }
    }

    // Where the symbols and wind arrows go: every 3 hours in the detailed days, then every
    // 6 in step with MET's 6-hour stretches (they start at 00, 06, 12 and 18 UTC); each at the
    // middle of its stretch, with the symbol of the stretch (of its middle hour while the
    // forecast is hourly). Stretches never overlap.
    readonly property var marks: {
        const out = []
        if (!hasData || periods.start === undefined)
            return out
        const starts = periods.start
        let free = start
        for (let i = 0; i < starts.length; ++i) {
            const hours = periods.hours[i]
            let step = 6
            let symbol = periods.symbol[i]
            if (hours === 1) {
                const at = new Date(starts[i])
                step = starts[i] < split ? 3 : 6
                if ((step === 3 ? at.getHours() : at.getUTCHours()) % step !== 0)
                    continue
                const middle = Math.min(i + step / 2, starts.length - 1)
                if (periods.hours[middle] === 1)
                    symbol = periods.symbol[middle]
            }
            if (starts[i] < free)
                continue
            free = starts[i] + step * hour
            out.push({ time: starts[i] + step / 2 * hour, symbol: symbol })
        }
        return out.filter(mark => mark.time < end)
    }
    readonly property real markSize: Math.max(0, Math.min(56, 0.9 * Math.min(xAt(start + 3 * hour) - xAt(start),
                                                                 xAt(split + 6 * hour) - xAt(split))))

    // 06, 12 and 18 o'clock in the detailed days: { time, label }. Labelled under the graph,
    // and faint lines in the panels.
    readonly property var dayHours: {
        const out = []
        for (let t = start + hour; t < split; t += hour) {
            const h = new Date(t).getHours()
            if (h % 6 === 0 && h !== 0)
                out.push({ time: t, label: (h < 10 ? "0" : "") + h })
        }
        return out
    }

    // Local days from today's on: { from, to, name }.
    readonly property var days: {
        const out = []
        if (!hasData)
            return out
        const day = new Date(start)
        day.setHours(0, 0, 0, 0)
        while (day.getTime() < end) {
            const next = new Date(day)
            next.setDate(next.getDate() + 1)
            out.push({ from: Math.max(day.getTime(), start), to: Math.min(next.getTime(), end), date: new Date(day) })
            day.setTime(next.getTime())
        }
        return out
    }

    Timer {
        interval: 60 * 1000
        repeat: true
        running: chart.visible
        triggeredOnStart: true
        onTriggered: chart.now = Date.now()
    }

    Text {
        anchors.centerIn: parent
        visible: !chart.hasData
        color: chart.labelColor
        font.pixelSize: 32
        text: qsTr("No forecast yet")
    }

    Column {
        anchors.fill: parent
        spacing: 16
        visible: chart.hasData

        readonly property real flexible: height - header.height - symbols.height - hours.height - 7 * spacing

        // Day names, each over its day.
        Item {
            id: header

            width: parent.width
            height: 44

            Repeater {
                model: chart.days

                delegate: Text {
                    required property var modelData

                    readonly property real span: chart.xAt(modelData.to) - chart.xAt(modelData.from)
                    readonly property bool today: modelData.date.toDateString() === new Date(chart.now).toDateString()

                    x: chart.xAt(modelData.from) + (span - width) / 2
                    anchors.verticalCenter: parent.verticalCenter
                    visible: span >= implicitWidth + 8
                    color: today ? "white" : "#cfd8dc"
                    font.pixelSize: 28
                    font.bold: true
                    text: today ? qsTr("Today")
                                : Qt.formatDate(modelData.date, span >= 200 ? "dddd d MMM" : span >= 130 ? "ddd d MMM" : "ddd d")
                }
            }
        }

        Item {
            id: symbols

            width: parent.width
            height: chart.markSize

            Repeater {
                model: chart.marks

                delegate: WeatherIcon {
                    required property var modelData

                    x: chart.xAt(modelData.time) - width / 2
                    width: chart.markSize
                    height: chart.markSize
                    symbol: modelData.symbol
                }
            }
        }

        CloudPanel {
            width: parent.width
            height: parent.flexible * 0.17
            graph: chart
        }

        TemperaturePanel {
            width: parent.width
            height: parent.flexible * 0.30
            graph: chart
        }

        PrecipitationPanel {
            width: parent.width
            height: parent.flexible * 0.14
            graph: chart
        }

        WindPanel {
            width: parent.width
            height: parent.flexible * 0.24
            graph: chart
        }

        HumidityPanel {
            width: parent.width
            height: parent.flexible * 0.15
            graph: chart
        }

        // Hours of the hourly days.
        Item {
            id: hours

            width: parent.width
            height: 28

            Repeater {
                // Not right next to now, where the label would sit on its line.
                model: chart.dayHours.filter(mark => mark.time >= chart.start + 2 * chart.hour)

                delegate: Text {
                    required property var modelData

                    x: chart.xAt(modelData.time) - width / 2
                    color: chart.labelColor
                    font.pixelSize: chart.labelSize
                    text: modelData.label
                }
            }
        }
    }
}
