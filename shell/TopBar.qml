import QtQuick
import TvShared.Ui
import TvShell.Audio
import TvShell.Common
import TvShell.Weather

// The bar above the places: a tab per place, and at the right the weather now, the time and
// Settings (a cog). Left/right only move the highlight; OK switches to the highlighted place
// (the highlight stays on the tab; Down goes into it). While something plays in the
// background, it sits left of the weather; OK there toggles pause. The weather and the time
// can't be highlighted.
FocusScope {
    id: bar

    property var tabs: []
    property int currentTab: 0

    // What plays in the background (title "" = nothing; then the item is hidden).
    property url nowPlayingIcon
    property string nowPlayingTitle
    property string nowPlayingArtist
    property bool nowPlayingPaused

    // The place whose weather shows here.
    required property WeatherForecast weather

    signal tabActivated(int index)
    signal settingsActivated()
    signal nowPlayingActivated()

    // The controller's shoulder buttons: switch directly to the previous/next place.
    function step(direction) {
        const next = currentTab + direction
        if (next >= 0 && next < tabs.length)
            currentTab = next
    }

    implicitHeight: 120

    Row {
        id: tabRow

        anchors.left: parent.left
        anchors.leftMargin: 32
        anchors.verticalCenter: parent.verticalCenter
        spacing: 16

        Repeater {
            id: tabRepeater

            model: bar.tabs

            delegate: BarButton {
                required property string modelData
                required property int index

                text: modelData
                selected: bar.currentTab === index
                // Entering the bar lands on the current place's tab.
                focus: bar.currentTab === index

                KeyNavigation.right: index + 1 < tabRepeater.count ? tabRepeater.itemAt(index + 1)
                                     : nowPlaying.visible ? nowPlaying : settingsButton
                KeyNavigation.left: index > 0 ? tabRepeater.itemAt(index - 1) : null
                Keys.onReturnPressed: {
                    bar.currentTab = index
                    bar.tabActivated(index)
                }
                Keys.onEnterPressed: {
                    bar.currentTab = index
                    bar.tabActivated(index)
                }
            }
        }
    }

    NowPlayingButton {
        id: nowPlaying

        anchors.right: weatherAndTime.left
        anchors.rightMargin: 40
        anchors.verticalCenter: parent.verticalCenter
        visible: bar.nowPlayingTitle.length > 0
        icon: bar.nowPlayingIcon
        title: bar.nowPlayingTitle
        artist: bar.nowPlayingArtist
        paused: bar.nowPlayingPaused

        KeyNavigation.left: tabRepeater.count > 0 ? tabRepeater.itemAt(tabRepeater.count - 1) : null
        KeyNavigation.right: settingsButton
        Keys.onReturnPressed: bar.nowPlayingActivated()
        Keys.onEnterPressed: bar.nowPlayingActivated()
        // It can go away while highlighted.
        onVisibleChanged: if (!visible && activeFocus) settingsButton.forceActiveFocus()
    }

    Row {
        id: weatherAndTime

        anchors.right: settingsButton.left
        anchors.rightMargin: 24
        anchors.verticalCenter: parent.verticalCenter
        spacing: 32

        WeatherNow {
            anchors.verticalCenter: parent.verticalCenter
            forecast: bar.weather
        }

        ClockText {
            anchors.verticalCenter: parent.verticalCenter
            color: "white"
            font.pixelSize: 40
        }
    }

    Rectangle {
        id: settingsButton

        anchors.right: parent.right
        anchors.rightMargin: 40
        anchors.verticalCenter: parent.verticalCenter
        width: 72
        height: 72
        radius: Theme.radius
        color: activeFocus ? Theme.focus : "transparent"

        Accessible.role: Accessible.Button
        Accessible.name: qsTr("Settings")

        CogIcon {
            anchors.centerIn: parent
            width: 44
            height: 44
            color: settingsButton.activeFocus ? Theme.textOnFocus : Theme.muted
        }

        KeyNavigation.left: nowPlaying.visible ? nowPlaying
                            : tabRepeater.count > 0 ? tabRepeater.itemAt(tabRepeater.count - 1) : null
        Keys.onReturnPressed: bar.settingsActivated()
        Keys.onEnterPressed: bar.settingsActivated()
    }
}
