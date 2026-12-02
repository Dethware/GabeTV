import QtQuick
import TvShell.Weather

// The weather now at one place: its icon and the temperature, rounded ("−2°").
Row {
    id: now

    required property WeatherForecast forecast
    property int iconSize: 56
    property int pixelSize: 36
    property color color: "white"

    spacing: 8
    visible: forecast.symbol.length > 0 && !isNaN(forecast.temperature)

    WeatherIcon {
        anchors.verticalCenter: parent.verticalCenter
        width: now.iconSize
        height: now.iconSize
        symbol: now.forecast.symbol
    }

    Text {
        anchors.verticalCenter: parent.verticalCenter
        color: now.color
        font.pixelSize: now.pixelSize
        // A real minus sign; -0 as 0.
        text: Math.round(now.forecast.temperature).toString().replace("-", "−").replace(/^−0$/, "0") + "°"
    }
}
