pragma ComponentBehavior: Bound

import QtQuick
import TvShared.Ui
import TvShell.Photos

// The albums in groups by the year of their latest photo, newest first: a heading per year,
// under it that year's albums in rows (the albums arrive sorted, newest first).
SectionGrid {
    id: groups

    required property ImmichClient immich
    // { id, name, count, cover, year } each, newest first.
    property var albums: []
    property real designWidth: 400
    property real designHeight: 316

    signal albumOpened(string albumId, string name)
    // Up from the first row.
    signal topReached()

    readonly property int count: albums.length

    gap: 24
    columns: Math.max(1, Math.floor((width + gap) / (designWidth + gap)))
    cardWidth: Math.floor((width - (columns - 1) * gap) / columns)
    cardHeight: Math.round(cardWidth * designHeight / designWidth)

    sections: {
        const result = []
        let year = null
        let section = null
        for (const album of albums) {
            if (album.year !== year) {
                year = album.year
                section = { heading: year > 0 ? String(year) : qsTr("Undated"), items: [] }
                result.push(section)
            }
            section.items.push(album)
        }
        return result
    }

    Keys.onUpPressed: topReached()
    Keys.onReturnPressed: event => {
        if (!event.isAutoRepeat && current)
            albumOpened(current.id, current.name)
    }
    Keys.onEnterPressed: event => {
        if (!event.isAutoRepeat && current)
            albumOpened(current.id, current.name)
    }

    delegate: PhotoTile {
        id: tile

        required property var modelData

        width: groups.cardWidth
        height: groups.cardHeight
        source: groups.immich.imageUrl(modelData.cover, "thumbnail")
        title: modelData.name
        subtitle: modelData.count
        current: groups.activeFocus && tile === groups.currentItem
    }
}
