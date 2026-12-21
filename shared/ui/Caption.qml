import QtQuick

// A line or a few of text in a box over whatever is shown: fades in with a `text`, and out
// when that becomes empty.
Rectangle {
    id: caption

    required property string text

    readonly property int padding: 40
    // The words stay while the box fades out.
    property string shown

    width: Math.min(label.implicitWidth, 1400) + 2 * padding
    height: label.height + padding
    radius: Theme.radius
    color: "#e6101418"
    border.color: "#40ffffff"
    border.width: 2
    opacity: text !== "" ? 1 : 0
    visible: opacity > 0

    Accessible.role: Accessible.StaticText
    Accessible.name: label.text

    onTextChanged: {
        if (text !== "")
            shown = text
    }

    Behavior on opacity { NumberAnimation { duration: 150 } }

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
        text: caption.shown
    }
}
