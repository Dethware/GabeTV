import QtQuick

// An app's logo (logos/README.md), by its file's name: "youtube", "jellyfin", "music"; nothing
// for "". It fits inside the item's size, whatever its shape.
Image {
    property string app

    source: app.length > 0 ? Qt.resolvedUrl("logos/" + app + ".svg") : ""
    sourceSize: Qt.size(width, height)
    fillMode: Image.PreserveAspectFit
    smooth: true
}
