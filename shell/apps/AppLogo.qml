import QtQuick

// An app's logo (logos/README.md), by its file's name: "youtube", "jellyfin", "music"; nothing
// for "". It fits inside the item's size, whatever its shape.
Image {
    property string app

    // How much bigger than the others this logo is drawn so it looks as big: a round logo
    // looks smaller than a squarish one in the same box. Multiply the box's size by it.
    readonly property real optical: app === "music" ? 1.25 : 1

    source: app.length > 0 ? Qt.resolvedUrl("logos/" + app + ".svg") : ""
    sourceSize: Qt.size(width, height)
    fillMode: Image.PreserveAspectFit
    smooth: true
}
