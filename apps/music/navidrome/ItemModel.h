#pragma once

#include <QAbstractListModel>
#include <QVariantList>
#include <QVariantMap>
#include <QtQml/qqmlregistration.h>

// A list of the API's objects (albums, artists, playlists, tracks) as they came, one map a
// row, for QML: a delegate reads its object as `item`. The library's lists, an album's
// tracks and the player's queue are all of this kind.
class ItemModel : public QAbstractListModel
{
    Q_OBJECT
    QML_ELEMENT
    QML_UNCREATABLE("Made by the Library and the Player")

    Q_PROPERTY(int count READ count NOTIFY countChanged)

public:
    enum Role { ItemRole = Qt::UserRole + 1, IdRole };

    explicit ItemModel(QObject *parent = nullptr);

    int rowCount(const QModelIndex &parent = {}) const override;
    QVariant data(const QModelIndex &index, int role) const override;
    QHash<int, QByteArray> roleNames() const override;

    int count() const { return int(m_items.size()); }
    const QVariantList &items() const { return m_items; }
    Q_INVOKABLE QVariantMap get(int row) const;
    // All of them, for the player (QML: a whole album to play).
    Q_INVOKABLE QVariantList all() const { return m_items; }

    // Everything replaced.
    void setItems(const QVariantList &items);
    // Brought up to date with `items` by their `id`: gone ones removed, the others changed in
    // place, new ones added at the end. A view keeps its place: for a refresh of the library.
    void merge(const QVariantList &items);
    void insert(int row, const QVariantList &items);
    void remove(int row);
    // Moves the row at `from` so that it ends up at `to`.
    void move(int from, int to);
    // Changes one row's object, for marks of our own on it.
    void set(int row, const QVariantMap &item);

signals:
    void countChanged();

private:
    QVariantList m_items;
};
