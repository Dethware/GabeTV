pragma Singleton

import QtQuick

// Shared colours and sizes for the shell and its own programs: dark background, tile
// surfaces, focus white, muted greys and accent blue.
QtObject {
    readonly property color background: "#101418"
    // Tiles, the bar, buttons at rest.
    readonly property color surface: "#1d252c"
    readonly property color text: "white"
    // Secondary text: artists, years, times.
    readonly property color muted: "#90a4ae"
    // Lines of lyrics not being sung, hints.
    readonly property color dim: "#546e7a"
    // What plays, the selected tab, progress.
    readonly property color accent: "#4fc3f7"
    // Text on a focused (white) item.
    readonly property color textOnFocus: "#101418"
    readonly property color mutedOnFocus: "#37474f"
    // The highlight on a focused item: a white fill, or a white frame around a cover.
    readonly property color focus: "white"
    readonly property int focusFrame: 6
    readonly property int radius: 8
    // The space around a page's content.
    readonly property int margin: 48
}
