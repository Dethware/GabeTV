import QtQuick
import TvShared.Ui
import TvShell.Assistant

// What the assistant understood, for as long as it is answering and a moment longer.
Rectangle {
    id: message

    required property AssistantClient client

    readonly property int padding: 40
    // The words stay while the box fades out.
    property string shown

    width: Math.min(label.implicitWidth, 1400) + 2 * padding
    height: label.height + padding
    radius: Theme.radius
    color: "#e6101418"
    border.color: "#40ffffff"
    border.width: 2
    opacity: client.message !== "" ? 1 : 0
    visible: opacity > 0

    Accessible.role: Accessible.StaticText
    Accessible.name: label.text

    Behavior on opacity { NumberAnimation { duration: 150 } }

    Connections {
        target: message.client
        function onMessageChanged() {
            if (message.client.message !== "")
                message.shown = message.client.message
        }
    }

    Text {
        id: label

        anchors.centerIn: parent
        width: Math.min(implicitWidth, 1400)
        horizontalAlignment: Text.AlignHCenter
        wrapMode: Text.Wrap
        maximumLineCount: 4
        elide: Text.ElideRight
        textFormat: Text.PlainText
        color: Theme.text
        font.pixelSize: 40
        text: message.shown
    }
}
