import QtQuick
import QtQuick.Shapes

// A cog, the sign for settings, drawn in `color` at any size.
Shape {
    id: cog

    property color color: "white"

    width: 48
    height: 48
    preferredRendererType: Shape.CurveRenderer

    ShapePath {
        fillColor: cog.color
        fillRule: ShapePath.OddEvenFill
        strokeColor: "transparent"
        scale: Qt.size(cog.width / 48, cog.height / 48)

        PathSvg {
            // Eight teeth around a hole, on a 48 × 48 grid.
            path: "M 18.6 7.4 L 20.6 1.3 L 27.4 1.3 L 29.4 7.4 L 32.0 8.4 L 37.7 5.5 L 42.5 10.3 L 39.6 16.0 "
                  + "L 40.6 18.6 L 46.7 20.6 L 46.7 27.4 L 40.6 29.4 L 39.6 32.0 L 42.5 37.7 L 37.7 42.5 "
                  + "L 32.0 39.6 L 29.4 40.6 L 27.4 46.7 L 20.6 46.7 L 18.6 40.6 L 16.0 39.6 L 10.3 42.5 "
                  + "L 5.5 37.7 L 8.4 32.0 L 7.4 29.4 L 1.3 27.4 L 1.3 20.6 L 7.4 18.6 L 8.4 16.0 L 5.5 10.3 "
                  + "L 10.3 5.5 L 16.0 8.4 Z M 31.5 24.0 A 7.5 7.5 0 1 0 16.5 24.0 A 7.5 7.5 0 1 0 31.5 24.0 Z"
        }
    }
}
