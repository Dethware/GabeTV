#pragma once

#include <QObject>
#include <QPointer>
#include <QQuickItem>
#include <QQuickWindow>
#include <QRectF>
#include <QtQml/qqmlregistration.h>

// Attached properties marking items for SpatialNav:
//
//   Nav.target: true     — a focusable leaf (button, tab, seek bar)
//   Nav.container: true  — a ListView, GridView/WrapGrid, or SectionGrid that owns internal
//                          movement and enters on its closest visible item
//   Nav.modal: true      — an overlay (menu, dialog) that confines search while visible
class NavAttached : public QObject
{
    Q_OBJECT
    QML_ANONYMOUS

    Q_PROPERTY(bool target READ target WRITE setTarget NOTIFY targetChanged)
    Q_PROPERTY(bool container READ container WRITE setContainer NOTIFY containerChanged)
    Q_PROPERTY(bool modal READ modal WRITE setModal NOTIFY modalChanged)

public:
    explicit NavAttached(QObject *parent = nullptr);

    bool target() const { return m_target; }
    void setTarget(bool target);

    bool container() const { return m_container; }
    void setContainer(bool container);

    bool modal() const { return m_modal; }
    void setModal(bool modal);

signals:
    void targetChanged();
    void containerChanged();
    void modalChanged();

private:
    bool m_target = false;
    bool m_container = false;
    bool m_modal = false;
};

class Nav : public QObject
{
    Q_OBJECT
    QML_ELEMENT
    QML_UNCREATABLE("Nav is only used through its attached properties")
    QML_ATTACHED(NavAttached)

public:
    explicit Nav(QObject *parent = nullptr);

    static NavAttached *qmlAttachedProperties(QObject *object);
};

// Geometric directional navigation for a QQuickWindow.
//
// Lets the focused item (and its enclosing views) handle arrow keys first. When an arrow key
// goes unaccepted (at a button or a list/grid edge), SpatialNav picks the visually closest
// visible target or container item in that direction, carrying a perpendicular axis anchor
// across wide items and keeping a reverse trail (unwinding multi-step jumps back to where
// you came from). Optional screen-edge wrap runs only on fresh presses (!isAutoRepeat).
class SpatialNav : public QObject
{
    Q_OBJECT
    QML_ELEMENT

    Q_PROPERTY(QQuickWindow *window READ window WRITE setWindow NOTIFY windowChanged)
    Q_PROPERTY(bool enabled READ enabled WRITE setEnabled NOTIFY enabledChanged)
    Q_PROPERTY(bool wrapX READ wrapX WRITE setWrapX NOTIFY wrapXChanged)
    Q_PROPERTY(bool wrapY READ wrapY WRITE setWrapY NOTIFY wrapYChanged)

public:
    explicit SpatialNav(QObject *parent = nullptr);
    ~SpatialNav() override;

    QQuickWindow *window() const { return m_window; }
    void setWindow(QQuickWindow *window);

    bool enabled() const { return m_enabled; }
    void setEnabled(bool enabled);

    bool wrapX() const { return m_wrapX; }
    void setWrapX(bool wrapX);

    bool wrapY() const { return m_wrapY; }
    void setWrapY(bool wrapY);

    // Forgets the axis anchor and last reverse jump (e.g. after programmatic navigation).
    Q_INVOKABLE void resetHistory();

signals:
    void windowChanged();
    void enabledChanged();
    void wrapXChanged();
    void wrapYChanged();

protected:
    bool eventFilter(QObject *watched, QEvent *event) override;

private:
    enum class Direction { None, Up, Down, Left, Right };

    struct NodeRef {
        QPointer<QQuickItem> item;
        // For ListView / GridView containers: model index (-1 for leaves).
        int index = -1;
        // For custom containers (SectionGrid): row and column (-1 otherwise).
        int row = -1;
        int column = -1;

        bool isValid() const { return !item.isNull(); }
        bool sameAs(const NodeRef &other) const
        {
            return item == other.item && index == other.index && row == other.row && column == other.column;
        }
    };

    struct Candidate {
        NodeRef ref;
        QRectF rect;
    };

    struct TargetGroup {
        QPointer<QQuickItem> item;
        QRectF rect;
        bool isContainer = false;
        QList<Candidate> members;
    };

    struct JumpRecord {
        NodeRef from;
        NodeRef to;
        Direction direction = Direction::None;
        bool wrapped = false;
        bool hadAnchorX = false;
        bool hadAnchorY = false;
        qreal anchorX = 0.0;
        qreal anchorY = 0.0;

        bool isValid() const { return direction != Direction::None && from.isValid() && to.isValid(); }
    };

    static Direction directionForKey(int key);
    static Direction opposite(Direction dir);
    static bool isVertical(Direction dir);

    void onActiveFocusChanged();
    void onInternalMove(Direction dir, const NodeRef &beforeNode, const QRectF &beforeRect);
    bool navigate(Direction dir, bool autoRepeat);

    QQuickItem *activeScope(bool *inModal = nullptr) const;
    NodeRef currentNode() const;
    QRectF nodeSceneRect(const NodeRef &node) const;
    QRectF nodeSpanRect(const NodeRef &node) const;
    bool isNodeVisibleInScope(const NodeRef &node, QQuickItem *scope) const;
    void collectGroups(QQuickItem *item, QQuickItem *excludeOwner, QList<TargetGroup> &out) const;
    void collectContainerMembers(QQuickItem *container, QList<Candidate> &out) const;
    void alignHorizontalContainer(QQuickItem *container, qreal anchorX);
    void focusNode(const NodeRef &node);

    const TargetGroup *pickBestGroup(const QList<TargetGroup> &groups, const QRectF &origin, const QRectF &spanRect,
                                     Direction dir, qreal anchor) const;
    const Candidate *pickBestMember(const QList<Candidate> &members, const QRectF &origin, Direction dir,
                                    qreal anchor) const;
    qreal anchorFor(Direction dir, const QRectF &origin);
    void updateAnchorAfterMove(Direction dir, const QRectF &landedRect);

    QPointer<QQuickWindow> m_window;
    bool m_enabled = true;
    bool m_wrapX = false;
    bool m_wrapY = false;

    bool m_dispatching = false;
    bool m_navigating = false;

    bool m_hasAnchorX = false;
    bool m_hasAnchorY = false;
    qreal m_anchorX = 0.0;
    qreal m_anchorY = 0.0;

    QList<JumpRecord> m_trail;
};
