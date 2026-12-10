#include "AlbumView.h"

#include "ItemModel.h"

namespace {

QVariantMap itemAt(const QModelIndex &index)
{
    return index.data(ItemModel::ItemRole).toMap();
}

QString text(const QVariantMap &item, const char *sortKey, const char *key)
{
    const QString sort = item.value(QLatin1StringView(sortKey)).toString();
    return sort.isEmpty() ? item.value(QLatin1StringView(key)).toString() : sort;
}

} // namespace

AlbumView::AlbumView(QObject *parent)
    : QSortFilterProxyModel(parent)
{
    m_collator.setCaseSensitivity(Qt::CaseInsensitive);
    m_collator.setNumericMode(true);
    setDynamicSortFilter(true);
    sort(0);
    connect(this, &QAbstractItemModel::rowsInserted, this, &AlbumView::countChanged);
    connect(this, &QAbstractItemModel::rowsRemoved, this, &AlbumView::countChanged);
    connect(this, &QAbstractItemModel::modelReset, this, &AlbumView::countChanged);
    connect(this, &QAbstractItemModel::layoutChanged, this, &AlbumView::countChanged);
}

void AlbumView::setKind(Kind kind)
{
    if (m_kind == kind)
        return;
    beginFilterChange();
    m_kind = kind;
    endFilterChange(QSortFilterProxyModel::Direction::Rows);
    emit kindChanged();
}

void AlbumView::setPlayedOnly(bool playedOnly)
{
    if (m_playedOnly == playedOnly)
        return;
    beginFilterChange();
    m_playedOnly = playedOnly;
    endFilterChange(QSortFilterProxyModel::Direction::Rows);
    emit playedOnlyChanged();
}

void AlbumView::setOrder(Order order)
{
    if (m_order == order)
        return;
    m_order = order;
    invalidate();
    emit orderChanged();
}

QVariantMap AlbumView::get(int row) const
{
    return itemAt(index(row, 0));
}

bool AlbumView::filterAcceptsRow(int sourceRow, const QModelIndex &sourceParent) const
{
    const QVariantMap item = itemAt(sourceModel()->index(sourceRow, 0, sourceParent));
    if (m_playedOnly && item.value(QStringLiteral("playCount")).toLongLong() <= 0)
        return false;
    if (m_kind == Kind::All)
        return true;
    return item.value(QStringLiteral("isCompilation")).toBool() == (m_kind == Kind::Compilations);
}

bool AlbumView::lessThan(const QModelIndex &left, const QModelIndex &right) const
{
    const QVariantMap a = itemAt(left);
    const QVariantMap b = itemAt(right);
    const int byName = m_collator.compare(text(a, "sortName", "name"), text(b, "sortName", "name"));

    switch (m_order) {
    case Order::ByName:
        break;
    case Order::ByArtist:
        if (const int c = m_collator.compare(a.value(QStringLiteral("artist")).toString(),
                                             b.value(QStringLiteral("artist")).toString()))
            return c < 0;
        if (const int year = a.value(QStringLiteral("year")).toInt() - b.value(QStringLiteral("year")).toInt())
            return year < 0;
        break;
    case Order::RecentlyAdded:
        // ISO times sort as text; newest first.
        if (const int c = QString::compare(a.value(QStringLiteral("created")).toString(),
                                           b.value(QStringLiteral("created")).toString()))
            return c > 0;
        break;
    case Order::MostPlayed:
        // Navidrome leaves out playCount for an album nobody played.
        if (const qint64 c = a.value(QStringLiteral("playCount")).toLongLong() - b.value(QStringLiteral("playCount")).toLongLong())
            return c > 0;
        break;
    }
    return byName < 0;
}
