#pragma once

#include <QDateTime>
#include <QHash>
#include <QObject>
#include <QTimer>
#include <QtQml/qqmlregistration.h>

// The photo each album and memory was last at, so opening it again goes back there. Kept for
// `keepFor` after the last visit; the places in ~/.local/state/tvshell/album-places.json, the
// setting in ~/.config/tvshell/tvshell.conf, [photos] group.
class AlbumPlaces : public QObject
{
    Q_OBJECT
    QML_ELEMENT

    // Seconds a place is kept after the last visit: 0 = not at all, -1 = for good.
    Q_PROPERTY(int keepFor READ keepFor WRITE setKeepFor NOTIFY keepForChanged)

public:
    explicit AlbumPlaces(QObject *parent = nullptr);
    ~AlbumPlaces() override;

    int keepFor() const { return m_keepFor; }
    void setKeepFor(int seconds);

    // `key`: "album:<id>" or "memory:<id>".
    Q_INVOKABLE void remember(const QString &key, const QString &assetId);
    // The asset to go back to, or "" if there is none (or it is too old).
    Q_INVOKABLE QString place(const QString &key) const;

signals:
    void keepForChanged();

private:
    struct Place {
        QString assetId;
        QDateTime visited;
    };

    bool expired(const Place &place) const;
    void load();
    void save();

    int m_keepFor = 7 * 24 * 3600;
    QHash<QString, Place> m_places;
    // Saving waits for the moves to settle: not a write per key press.
    QTimer m_saveTimer;
};
