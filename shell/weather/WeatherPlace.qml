pragma ComponentBehavior: Bound

import QtQuick
import TvShell.Common
import TvShell.Weather

// The Weather place: a tab per location and the chosen one's forecast as a graph. Left and
// right switch the location at once; Up goes back to the top bar.
FocusScope {
    id: place

    required property list<WeatherForecast> forecasts
    property int current: 0

    readonly property WeatherForecast forecast: forecasts[current]

    Row {
        id: tabs

        anchors.left: parent.left
        anchors.leftMargin: 32
        anchors.top: parent.top
        anchors.topMargin: 16
        spacing: 16

        Repeater {
            id: tabRepeater

            model: place.forecasts

            delegate: BarButton {
                required property WeatherForecast modelData
                required property int index

                text: modelData.name
                selected: place.current === index
                focus: place.current === index

                onActiveFocusChanged: if (activeFocus) place.current = index
                KeyNavigation.right: index + 1 < tabRepeater.count ? tabRepeater.itemAt(index + 1) : null
                KeyNavigation.left: index > 0 ? tabRepeater.itemAt(index - 1) : null
            }
        }
    }

    // The weather now, and when the forecast was made.
    Row {
        anchors.right: parent.right
        anchors.rightMargin: 48
        anchors.verticalCenter: tabs.verticalCenter
        spacing: 32

        WeatherNow {
            anchors.verticalCenter: parent.verticalCenter
            forecast: place.forecast
            iconSize: 72
            pixelSize: 48
        }

        Text {
            anchors.verticalCenter: parent.verticalCenter
            visible: place.forecast.loaded
            color: "#90a4ae"
            font.pixelSize: 26
            text: qsTr("Forecast from %1").arg(Qt.formatTime(place.forecast.made, "hh:mm"))
        }
    }

    ForecastGraph {
        anchors.left: parent.left
        anchors.right: parent.right
        anchors.top: tabs.bottom
        anchors.bottom: credit.top
        anchors.leftMargin: 32
        anchors.rightMargin: 48
        anchors.topMargin: 24
        anchors.bottomMargin: 12
        forecast: place.forecast
        peers: place.forecasts
    }

    // MET's data is CC BY 4.0: credit and licence.
    Text {
        id: credit

        anchors.right: parent.right
        anchors.rightMargin: 48
        anchors.bottom: parent.bottom
        anchors.bottomMargin: 16
        color: "#607d8b"
        font.pixelSize: 22
        text: qsTr("Weather data from MET Norway (yr.no), CC BY 4.0")
    }
}
