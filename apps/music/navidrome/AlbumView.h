#pragma once

#include <QCollator>
#include <QSortFilterProxyModel>
#include <QtQml/qqmlregistration.h>

// Some of the library's albums in some order, for a grid: the artists' own releases or the
// compilations, by name, artist, when they were added or how often they were played.
class AlbumView : public QSortFilterProxyModel
{
    Q_OBJECT
    QML_ELEMENT

    Q_PROPERTY(Kind kind READ kind WRITE setKind NOTIFY kindChanged)
    Q_PROPERTY(Order order READ order WRITE setOrder NOTIFY orderChanged)
    // Only albums played at least once (for Most played).
    Q_PROPERTY(bool playedOnly READ playedOnly WRITE setPlayedOnly NOTIFY playedOnlyChanged)
    Q_PROPERTY(int count READ count NOTIFY countChanged)

public:
    enum class Kind { All, Releases, Compilations };
    Q_ENUM(Kind)
    enum class Order { ByName, ByArtist, RecentlyAdded, MostPlayed };
    Q_ENUM(Order)

    explicit AlbumView(QObject *parent = nullptr);

    Kind kind() const { return m_kind; }
    void setKind(Kind kind);
    Order order() const { return m_order; }
    void setOrder(Order order);
    bool playedOnly() const { return m_playedOnly; }
    void setPlayedOnly(bool playedOnly);
    int count() const { return rowCount(); }

    Q_INVOKABLE QVariantMap get(int row) const;

signals:
    void kindChanged();
    void orderChanged();
    void playedOnlyChanged();
    void countChanged();

protected:
    bool filterAcceptsRow(int sourceRow, const QModelIndex &sourceParent) const override;
    bool lessThan(const QModelIndex &left, const QModelIndex &right) const override;

private:
    Kind m_kind = Kind::All;
    Order m_order = Order::ByName;
    bool m_playedOnly = false;
    // Letters as a person reads them: case and accents aside, numbers by value.
    QCollator m_collator;
};
