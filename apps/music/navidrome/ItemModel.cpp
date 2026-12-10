#include "ItemModel.h"

#include <QHash>
#include <QSet>

namespace {

QString idOf(const QVariant &item)
{
    return item.toMap().value(QStringLiteral("id")).toString();
}

} // namespace

ItemModel::ItemModel(QObject *parent)
    : QAbstractListModel(parent)
{
}

int ItemModel::rowCount(const QModelIndex &parent) const
{
    return parent.isValid() ? 0 : int(m_items.size());
}

QVariant ItemModel::data(const QModelIndex &index, int role) const
{
    if (!index.isValid() || index.row() >= m_items.size())
        return {};
    if (role == ItemRole)
        return m_items[index.row()];
    if (role == IdRole)
        return idOf(m_items[index.row()]);
    return {};
}

QHash<int, QByteArray> ItemModel::roleNames() const
{
    return {{ItemRole, "item"}, {IdRole, "itemId"}};
}

QVariantMap ItemModel::get(int row) const
{
    return row >= 0 && row < m_items.size() ? m_items[row].toMap() : QVariantMap{};
}

void ItemModel::setItems(const QVariantList &items)
{
    // Filling an empty list is an insertion, not a reset: after a reset a view has no current
    // row, and the first key pressed in it only made the first row current.
    if (m_items.isEmpty()) {
        insert(0, items);
        return;
    }
    if (items.isEmpty()) {
        beginRemoveRows({}, 0, int(m_items.size()) - 1);
        m_items.clear();
        endRemoveRows();
        emit countChanged();
        return;
    }
    beginResetModel();
    m_items = items;
    endResetModel();
    emit countChanged();
}

void ItemModel::merge(const QVariantList &items)
{
    QHash<QString, QVariant> fresh;
    for (const QVariant &item : items)
        fresh.insert(idOf(item), item);

    for (int row = int(m_items.size()) - 1; row >= 0; --row) {
        if (!fresh.contains(idOf(m_items[row])))
            remove(row);
    }
    QSet<QString> present;
    for (int row = 0; row < m_items.size(); ++row) {
        const QString id = idOf(m_items[row]);
        present.insert(id);
        const QVariant &now = fresh[id];
        if (now != m_items[row]) {
            m_items[row] = now;
            emit dataChanged(index(row), index(row));
        }
    }
    QVariantList added;
    for (const QVariant &item : items) {
        if (!present.contains(idOf(item)))
            added.append(item);
    }
    insert(int(m_items.size()), added);
}

void ItemModel::insert(int row, const QVariantList &items)
{
    if (items.isEmpty())
        return;
    row = std::clamp(row, 0, int(m_items.size()));
    beginInsertRows({}, row, row + int(items.size()) - 1);
    for (int i = 0; i < items.size(); ++i)
        m_items.insert(row + i, items[i]);
    endInsertRows();
    emit countChanged();
}

void ItemModel::remove(int row)
{
    if (row < 0 || row >= m_items.size())
        return;
    beginRemoveRows({}, row, row);
    m_items.removeAt(row);
    endRemoveRows();
    emit countChanged();
}

void ItemModel::move(int from, int to)
{
    if (from == to || from < 0 || to < 0 || from >= m_items.size() || to >= m_items.size())
        return;
    // Qt names the row the moved one goes before, counted before the move.
    beginMoveRows({}, from, from, {}, to > from ? to + 1 : to);
    m_items.move(from, to);
    endMoveRows();
}

void ItemModel::set(int row, const QVariantMap &item)
{
    if (row < 0 || row >= m_items.size())
        return;
    m_items[row] = item;
    emit dataChanged(index(row), index(row));
}
