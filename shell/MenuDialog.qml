import QtQuick
import TvShared.Ui
import TvShell.Power

// The shell's menu, over whatever is on screen (the shell, an app, a game, Steam), as Steam's
// own menu is over a game: opened by holding the remote's Power. Back, Cancel, Power or a
// while without a key dismisses it, back to what was on screen.
FocusScope {
    id: dialog

    required property PowerActions actions
    required property RemoteLink remote

    // Gone, by a choice or dismissed.
    signal closed()
    // Gone without a choice.
    signal dismissed()
    signal settingsRequested()
    signal screenOffRequested()
    // Sleep was picked. Not done here: the idle chain waits for the remote to let go first.
    signal sleepRequested()

    property string message

    function open() {
        message = ""
        // Start on Cancel, so a stray OK does nothing.
        choices.currentIndex = choices.count - 1
        visible = true
        forceActiveFocus()
        untouched.restart()
    }

    function close() {
        untouched.stop()
        visible = false
        closed()
    }

    function dismiss() {
        close()
        dismissed()
    }

    function activate(action) {
        switch (action) {
        case "settings":
            close()
            settingsRequested()
            break
        case "screenOff":
            close()
            screenOffRequested()
            break
        case "sleep":
            close()
            sleepRequested()
            break
        case "powerOff":
            close()
            actions.powerOff()
            break
        case "restart":
            close()
            actions.restart()
            break
        case "remote":
            // Closed first: any key now would connect it again.
            close()
            remote.disconnectSoon()
            break
        case "controllers":
            actions.turnOffControllers()
            break
        default:
            dismiss()
        }
    }

    visible: false

    Connections {
        target: dialog.actions
        function onControllersTurnedOff(count) {
            if (!dialog.visible)
                return
            if (count === 0)
                dialog.message = qsTr("No controllers to switch off.")
            else if (count === 1)
                dialog.message = qsTr("Switched off 1 controller.")
            else
                dialog.message = qsTr("Switched off %1 controllers.").arg(count)
        }
    }

    Timer {
        id: untouched

        interval: 20000
        onTriggered: dialog.dismiss()
    }

    Keys.onBackPressed: dismiss()
    Keys.onEscapePressed: dismiss()

    Rectangle {
        anchors.fill: parent
        color: "#d0000000"
    }

    Rectangle {
        anchors.centerIn: parent
        width: 900
        height: content.implicitHeight + 96
        radius: 16
        color: Theme.surface

        Column {
            id: content

            anchors.left: parent.left
            anchors.right: parent.right
            anchors.top: parent.top
            anchors.margins: 48
            spacing: 24

            Text {
                color: "white"
                font.pixelSize: 48
                text: qsTr("Menu")
            }

            ListView {
                id: choices

                width: parent.width
                height: contentHeight
                spacing: 8
                focus: true
                interactive: false
                // Off by default when not interactive.
                keyNavigationEnabled: true

                // Disconnect remote only while it is connected.
                model: [
                    { action: "settings", label: qsTr("Settings") },
                    { action: "screenOff", label: qsTr("Turn off screen") },
                    { action: "sleep", label: qsTr("Sleep") },
                    { action: "restart", label: qsTr("Restart") },
                    { action: "powerOff", label: qsTr("Power off") },
                    { action: "controllers", label: qsTr("Turn off controllers") },
                    { action: "remote", label: qsTr("Disconnect remote") },
                    { action: "cancel", label: qsTr("Cancel") },
                ].filter(choice => choice.action !== "remote" || dialog.remote.connected)

                delegate: Rectangle {
                    id: choice

                    required property var modelData

                    readonly property bool current: ListView.isCurrentItem

                    width: ListView.view.width
                    height: 80
                    radius: Theme.radius
                    color: current ? Theme.focus : "#2a343d"

                    Accessible.role: Accessible.MenuItem
                    Accessible.name: modelData.label

                    Text {
                        anchors.left: parent.left
                        anchors.leftMargin: 32
                        anchors.verticalCenter: parent.verticalCenter
                        color: choice.current ? Theme.textOnFocus : Theme.text
                        font.pixelSize: 32
                        text: choice.modelData.label
                    }
                }

                // Any key, before the list moves on it: the dialog stays a while longer.
                Keys.priority: Keys.BeforeItem
                Keys.onPressed: event => {
                    untouched.restart()
                    event.accepted = false
                }
                Keys.onReturnPressed: dialog.activate(model[currentIndex].action)
                Keys.onEnterPressed: dialog.activate(model[currentIndex].action)
            }

            Text {
                width: parent.width
                visible: dialog.message.length > 0
                color: "#b0bec5"
                font.pixelSize: 28
                wrapMode: Text.Wrap
                text: dialog.message
            }
        }
    }
}
