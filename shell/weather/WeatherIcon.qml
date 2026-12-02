import QtQuick

// Yr's icon for a symbol code ("partlycloudy_day"); nothing for "".
Image {
    property string symbol

    source: symbol.length > 0 ? Qt.resolvedUrl("icons/" + symbol + ".svg") : ""
    sourceSize: Qt.size(width, height)
    fillMode: Image.PreserveAspectFit
    smooth: true
}
