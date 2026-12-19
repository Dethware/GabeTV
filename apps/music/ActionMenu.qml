pragma ComponentBehavior: Bound

import QtQuick
import TvShared.Input
import TvShared.Ui

// What can be done with one thing (an album, a track, a queue entry), over everything else,
// which it blocks: open() with a title and a list of { text, action }. Up and Down choose, OK
// does it (pressed while the menu is open: the OK still held from opening it doesn't count),
// Back closes it (Main.qml).
FocusScope {
    id: menu

    Nav.modal: true

    property string title
    property var actions: []
    readonly property bool opened: visible

    // Where the keys go back to when it closes.
    property Item returnTo: null

    function open(title, actions) {
        menu.title = title
        menu.actions = actions
        returnTo = Window.activeFocusItem
        list.currentIndex = 0
        visible = true
        list.forceActiveFocus()
    }

    function close() {
        visible = false
        okHold.cancel()
        if (returnTo)
            returnTo.forceActiveFocus()
    }

    visible: false
    z: 100

    Rectangle {
        anchors.fill: parent
        color: "#c0000000"
    }

    Rectangle {
        anchors.centerIn: parent
        width: 720
        height: content.height + 64
        radius: 16
        color: Theme.surface

        Column {
            id: content

            anchors.centerIn: parent
            width: parent.width - 64
            spacing: 24

            Text {
                width: parent.width
                color: Theme.text
                font.pixelSize: 34
                font.weight: Font.DemiBold
                elide: Text.ElideRight
                text: menu.title
            }

            ListView {
                id: list

                width: parent.width
                height: contentHeight
                interactive: false
                // Not interactive (nothing to flick), but the arrows still choose.
                keyNavigationEnabled: true
                spacing: 8
                model: menu.actions

                Keys.onPressed: event => okHold.press(event)
                Keys.onReleased: event => okHold.release(event)

                delegate: Rectangle {
                    id: row

                    required property var modelData
                    required property int index

                    readonly property bool highlighted: ListView.isCurrentItem && list.activeFocus

                    width: list.width
                    height: 80
                    radius: Theme.radius
                    color: highlighted ? Theme.focus : "transparent"

                    Text {
                        anchors.left: parent.left
                        anchors.leftMargin: 24
                        anchors.right: parent.right
                        anchors.rightMargin: 24
                        anchors.verticalCenter: parent.verticalCenter
                        color: row.highlighted ? Theme.textOnFocus : Theme.text
                        font.pixelSize: 32
                        elide: Text.ElideRight
                        text: row.modelData.text
                    }
                }
            }
        }
    }

    // Only a fresh press of OK chooses: the one that opened the menu is still down.
    HoldOk {
        id: okHold

        interval: 100000
        onClicked: {
            const action = menu.actions[list.currentIndex]
            menu.close()
            if (action)
                action.action()
        }
    }
}
