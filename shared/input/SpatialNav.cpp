#include "SpatialNav.h"

#include <QCoreApplication>
#include <QKeyEvent>
#include <QMetaMethod>
#include <QQmlEngine>

#include <algorithm>
#include <cmath>
#include <limits>

namespace {

// A delegate must have at least this fraction of its area inside the clipped viewport to be
// entered by spatial navigation (skips off-screen cacheBuffer delegates and peeking slivers).
constexpr qreal MinVisibleFraction = 0.40;
constexpr qreal EdgeTolerance = 4.0;
// Stronger penalty for perpendicular misalignment than primary-axis distance.
constexpr qreal PerpendicularWeight = 2.5;
constexpr qreal CenterTieBreakWeight = 0.01;
// Breadcrumb depth for unwinding multi-step spatial jumps (e.g. shelf -> seekRow -> button).
constexpr int MaxTrailLength = 16;

NavAttached *navOf(QQuickItem *item)
{
    if (!item)
        return nullptr;
    return qobject_cast<NavAttached *>(qmlAttachedPropertiesObject<Nav>(item, false));
}

bool isItemRenderable(const QQuickItem *item)
{
    return item && item->isVisible() && item->isEnabled() && item->opacity() > 0.0;
}

bool isDescendantOf(const QQuickItem *item, const QQuickItem *ancestor)
{
    for (const QQuickItem *p = item; p; p = p->parentItem()) {
        if (p == ancestor)
            return true;
    }
    return false;
}

// Scene-space rect clipped by every ancestor with clip: true and the window bounds.
// Returns an empty rect if the item or any ancestor is hidden, disabled, transparent, or
// clipped away.
QRectF clippedSceneRect(QQuickItem *item, QQuickWindow *window)
{
    if (!window || !isItemRenderable(item))
        return {};
    if (item->width() <= 0.0 || item->height() <= 0.0)
        return {};

    QRectF clip(0.0, 0.0, qreal(window->width()), qreal(window->height()));
    for (QQuickItem *p = item->parentItem(); p; p = p->parentItem()) {
        if (!isItemRenderable(p))
            return {};
        if (p->clip()) {
            clip = clip.intersected(p->mapRectToScene(p->boundingRect()));
            if (clip.isEmpty())
                return {};
        }
    }

    const QRectF full = item->mapRectToScene(item->boundingRect());
    return full.intersected(clip);
}

bool hasNamedMethod(const QObject *obj, const char *name)
{
    if (!obj)
        return false;
    const QMetaObject *mo = obj->metaObject();
    for (int i = 0; i < mo->methodCount(); ++i) {
        if (mo->method(i).name() == name)
            return true;
    }
    return false;
}

bool isHorizontalListView(QQuickItem *item)
{
    if (!item)
        return false;
    const QVariant orient = item->property("orientation");
    // QtQuick ListView.Horizontal == Qt::Horizontal == 1.
    return orient.isValid() && orient.toInt() == Qt::Horizontal;
}

// Finds the topmost (highest paint order / z) visible modal item under `root`.
void findTopmostModal(QQuickItem *item, QQuickItem *&best)
{
    if (!isItemRenderable(item))
        return;
    if (const NavAttached *nav = navOf(item); nav && nav->modal())
        best = item;

    QList<QQuickItem *> children = item->childItems();
    std::stable_sort(children.begin(), children.end(),
                     [](const QQuickItem *a, const QQuickItem *b) { return a->z() < b->z(); });
    for (QQuickItem *child : children)
        findTopmostModal(child, best);
}

QQuickItem *nearestNavOwner(QQuickItem *item)
{
    for (QQuickItem *p = item; p; p = p->parentItem()) {
        if (const NavAttached *nav = navOf(p); nav && (nav->target() || nav->container()))
            return p;
    }
    return nullptr;
}

int indexAtPoint(QQuickItem *view, qreal x, qreal y)
{
    int idx = -1;
    QMetaObject::invokeMethod(view, "indexAt", Qt::DirectConnection, qReturnArg(idx), x, y);
    return idx;
}

QQuickItem *itemAtIndex(QQuickItem *view, int idx)
{
    QQuickItem *result = nullptr;
    QMetaObject::invokeMethod(view, "itemAtIndex", Qt::DirectConnection, qReturnArg(result), idx);
    return result;
}

qreal distanceToSpan(qreal value, qreal minVal, qreal maxVal)
{
    if (value < minVal)
        return minVal - value;
    if (value > maxVal)
        return value - maxVal;
    return 0.0;
}

} // namespace

NavAttached::NavAttached(QObject *parent)
    : QObject(parent)
{
}

void NavAttached::setTarget(bool target)
{
    if (m_target == target)
        return;
    m_target = target;
    emit targetChanged();
}

void NavAttached::setContainer(bool container)
{
    if (m_container == container)
        return;
    m_container = container;
    emit containerChanged();
}

void NavAttached::setModal(bool modal)
{
    if (m_modal == modal)
        return;
    m_modal = modal;
    emit modalChanged();
}

Nav::Nav(QObject *parent)
    : QObject(parent)
{
}

NavAttached *Nav::qmlAttachedProperties(QObject *object)
{
    return new NavAttached(object);
}

SpatialNav::SpatialNav(QObject *parent)
    : QObject(parent)
{
}

SpatialNav::~SpatialNav()
{
    if (m_window)
        m_window->removeEventFilter(this);
}

void SpatialNav::setWindow(QQuickWindow *window)
{
    if (m_window == window)
        return;
    if (m_window) {
        m_window->removeEventFilter(this);
        disconnect(m_window, &QQuickWindow::activeFocusItemChanged, this, &SpatialNav::onActiveFocusChanged);
    }
    m_window = window;
    resetHistory();
    if (m_window) {
        m_window->installEventFilter(this);
        connect(m_window, &QQuickWindow::activeFocusItemChanged, this, &SpatialNav::onActiveFocusChanged);
    }
    emit windowChanged();
}

void SpatialNav::setEnabled(bool enabled)
{
    if (m_enabled == enabled)
        return;
    m_enabled = enabled;
    emit enabledChanged();
}

void SpatialNav::setWrapX(bool wrapX)
{
    if (m_wrapX == wrapX)
        return;
    m_wrapX = wrapX;
    emit wrapXChanged();
}

void SpatialNav::setWrapY(bool wrapY)
{
    if (m_wrapY == wrapY)
        return;
    m_wrapY = wrapY;
    emit wrapYChanged();
}

void SpatialNav::resetHistory()
{
    m_trail.clear();
    m_hasAnchorX = false;
    m_hasAnchorY = false;
}

SpatialNav::Direction SpatialNav::directionForKey(int key)
{
    switch (key) {
    case Qt::Key_Up:
        return Direction::Up;
    case Qt::Key_Down:
        return Direction::Down;
    case Qt::Key_Left:
        return Direction::Left;
    case Qt::Key_Right:
        return Direction::Right;
    default:
        return Direction::None;
    }
}

SpatialNav::Direction SpatialNav::opposite(Direction dir)
{
    switch (dir) {
    case Direction::Up:
        return Direction::Down;
    case Direction::Down:
        return Direction::Up;
    case Direction::Left:
        return Direction::Right;
    case Direction::Right:
        return Direction::Left;
    default:
        return Direction::None;
    }
}

bool SpatialNav::isVertical(Direction dir)
{
    return dir == Direction::Up || dir == Direction::Down;
}

void SpatialNav::onActiveFocusChanged()
{
    if (!m_navigating && !m_dispatching)
        resetHistory();
}

bool SpatialNav::eventFilter(QObject *watched, QEvent *event)
{
    if (!m_enabled || m_dispatching || watched != m_window || event->type() != QEvent::KeyPress)
        return false;

    auto *key = static_cast<QKeyEvent *>(event);
    const Direction dir = directionForKey(key->key());
    if (dir == Direction::None)
        return false;

    const NodeRef beforeNode = currentNode();
    const QRectF beforeRect = nodeSceneRect(beforeNode);

    // Let the currently focused item / container handle internal navigation first.
    m_dispatching = true;
    key->setAccepted(false);
    QCoreApplication::sendEvent(m_window, key);
    m_dispatching = false;

    if (key->isAccepted()) {
        onInternalMove(dir, beforeNode, beforeRect);
        return true;
    }

    if (navigate(dir, key->isAutoRepeat()))
        key->accept();
    return true;
}

void SpatialNav::onInternalMove(Direction dir, const NodeRef &beforeNode, const QRectF &beforeRect)
{
    const NodeRef afterNode = currentNode();
    // Acting in place (e.g. Left/Right seeking on the seek bar) didn't change focus at all:
    // keep both the return trail and the axis anchor intact.
    if (beforeNode.sameAs(afterNode))
        return;

    // Moving to a different item internally (e.g. scrolling a list/grid) invalidates the trail.
    m_trail.clear();
    // Moving vertically between nested horizontal containers (e.g. Home's shelves): align the
    // newly entered shelf to the horizontal anchor from the shelf we left.
    if (isVertical(dir) && beforeNode.isValid() && afterNode.isValid() && beforeNode.item != afterNode.item
        && isHorizontalListView(afterNode.item)) {
        const qreal anchorX = m_hasAnchorX ? m_anchorX : (beforeRect.isValid() ? beforeRect.center().x() : 0.0);
        if (m_hasAnchorX || beforeRect.isValid()) {
            m_anchorX = anchorX;
            m_hasAnchorX = true;
            m_hasAnchorY = false;
            m_navigating = true;
            alignHorizontalContainer(afterNode.item, anchorX);
            m_navigating = false;
            return;
        }
    }

    const QRectF afterRect = nodeSceneRect(afterNode);
    if (!afterRect.isValid())
        return;

    if (isVertical(dir)) {
        if (!m_hasAnchorX || beforeNode.item != afterNode.item) {
            m_anchorX = afterRect.center().x();
            m_hasAnchorX = true;
        }
        m_hasAnchorY = false;
    } else {
        m_anchorX = afterRect.center().x();
        m_hasAnchorX = true;
        if (!m_hasAnchorY || beforeNode.item != afterNode.item) {
            m_anchorY = afterRect.center().y();
            m_hasAnchorY = true;
        }
    }
}

QQuickItem *SpatialNav::activeScope(bool *inModal) const
{
    if (!m_window)
        return nullptr;
    QQuickItem *root = m_window->contentItem();
    QQuickItem *modal = nullptr;
    findTopmostModal(root, modal);
    if (inModal)
        *inModal = (modal != nullptr);
    return modal ? modal : root;
}

SpatialNav::NodeRef SpatialNav::currentNode() const
{
    if (!m_window)
        return {};
    QQuickItem *focused = m_window->activeFocusItem();
    QQuickItem *owner = nearestNavOwner(focused);
    if (!owner)
        return {focused, -1, -1, -1};

    NodeRef ref;
    ref.item = owner;
    if (const NavAttached *nav = navOf(owner); nav && nav->container()) {
        if (hasNamedMethod(owner, "currentNavItem")) {
            ref.row = owner->property("row").toInt();
            ref.column = owner->property("column").toInt();
        } else {
            ref.index = owner->property("currentIndex").toInt();
        }
    }
    return ref;
}

QRectF SpatialNav::nodeSceneRect(const NodeRef &node) const
{
    if (!m_window || !node.isValid())
        return {};
    QQuickItem *item = node.item;
    if (const NavAttached *nav = navOf(item); nav && nav->container()) {
        QQuickItem *delegate = nullptr;
        if (hasNamedMethod(item, "currentNavItem")) {
            QVariant rv;
            QMetaObject::invokeMethod(item, "currentNavItem", Qt::DirectConnection, qReturnArg(rv));
            delegate = rv.value<QQuickItem *>();
        } else if (node.index >= 0 && hasNamedMethod(item, "itemAtIndex")) {
            delegate = itemAtIndex(item, node.index);
        } else {
            delegate = item->property("currentItem").value<QQuickItem *>();
        }
        if (delegate) {
            const QRectF r = clippedSceneRect(delegate, m_window);
            if (!r.isEmpty())
                return r;
            const QRectF full = delegate->mapRectToScene(delegate->boundingRect());
            if (!full.isEmpty())
                return full;
        }
    }
    const QRectF r = clippedSceneRect(item, m_window);
    return !r.isEmpty() ? r : item->mapRectToScene(item->boundingRect());
}

// Viewport span of the node's owning container (or the leaf itself), used to decide horizontal
// band overlap when leaving a container sideways (e.g. Track 1 -> artistButton on AlbumPage).
QRectF SpatialNav::nodeSpanRect(const NodeRef &node) const
{
    if (!m_window || !node.isValid())
        return {};
    const QRectF r = clippedSceneRect(node.item, m_window);
    return !r.isEmpty() ? r : node.item->mapRectToScene(node.item->boundingRect());
}

bool SpatialNav::isNodeVisibleInScope(const NodeRef &node, QQuickItem *scope) const
{
    if (!m_window || !node.isValid() || !scope || !isDescendantOf(node.item, scope))
        return false;
    QQuickItem *item = node.item;
    if (const NavAttached *nav = navOf(item); nav && nav->container()) {
        if (hasNamedMethod(item, "navCandidates")) {
            QVariant rv;
            QMetaObject::invokeMethod(item, "navCandidates", Qt::DirectConnection, qReturnArg(rv));
            const QVariantList list = rv.toList();
            for (const QVariant &entry : list) {
                const QVariantMap map = entry.toMap();
                if (map.value(QStringLiteral("row")).toInt() == node.row
                    && map.value(QStringLiteral("column")).toInt() == node.column) {
                    auto *tile = map.value(QStringLiteral("item")).value<QQuickItem *>();
                    return !clippedSceneRect(tile, m_window).isEmpty();
                }
            }
            return false;
        }
        if (node.index < 0 || !hasNamedMethod(item, "itemAtIndex"))
            return false;
        QQuickItem *delegate = itemAtIndex(item, node.index);
        if (!delegate)
            return false;
        const QRectF full = delegate->mapRectToScene(delegate->boundingRect());
        const QRectF vis = clippedSceneRect(delegate, m_window);
        if (full.width() <= 0.0 || full.height() <= 0.0 || vis.isEmpty())
            return false;
        return (vis.width() * vis.height()) >= MinVisibleFraction * (full.width() * full.height());
    }
    return !clippedSceneRect(item, m_window).isEmpty();
}

void SpatialNav::collectContainerMembers(QQuickItem *container, QList<Candidate> &out) const
{
    if (hasNamedMethod(container, "navCandidates")) {
        QVariant rv;
        QMetaObject::invokeMethod(container, "navCandidates", Qt::DirectConnection, qReturnArg(rv));
        const QVariantList list = rv.toList();
        for (const QVariant &entry : list) {
            const QVariantMap map = entry.toMap();
            auto *tile = map.value(QStringLiteral("item")).value<QQuickItem *>();
            if (!tile)
                continue;
            const QRectF full = tile->mapRectToScene(tile->boundingRect());
            const QRectF vis = clippedSceneRect(tile, m_window);
            if (full.width() <= 0.0 || full.height() <= 0.0 || vis.isEmpty())
                continue;
            if ((vis.width() * vis.height()) < MinVisibleFraction * (full.width() * full.height()))
                continue;
            NodeRef ref;
            ref.item = container;
            ref.row = map.value(QStringLiteral("row")).toInt();
            ref.column = map.value(QStringLiteral("column")).toInt();
            out.push_back({ref, vis});
        }
        return;
    }

    auto *content = container->property("contentItem").value<QQuickItem *>();
    if (!content || !hasNamedMethod(container, "indexAt") || !hasNamedMethod(container, "itemAtIndex"))
        return;

    const QList<QQuickItem *> children = content->childItems();
    for (QQuickItem *child : children) {
        if (!isItemRenderable(child) || child->width() <= 0.0 || child->height() <= 0.0)
            continue;
        const int idx = indexAtPoint(container, child->x() + child->width() * 0.5, child->y() + child->height() * 0.5);
        if (idx < 0 || itemAtIndex(container, idx) != child)
            continue;
        const QRectF full = child->mapRectToScene(child->boundingRect());
        const QRectF vis = clippedSceneRect(child, m_window);
        if (full.width() <= 0.0 || full.height() <= 0.0 || vis.isEmpty())
            continue;
        if ((vis.width() * vis.height()) < MinVisibleFraction * (full.width() * full.height()))
            continue;
        NodeRef ref;
        ref.item = container;
        ref.index = idx;
        out.push_back({ref, vis});
    }
}

void SpatialNav::collectGroups(QQuickItem *item, QQuickItem *excludeOwner, QList<TargetGroup> &out) const
{
    if (!isItemRenderable(item))
        return;

    if (const NavAttached *nav = navOf(item)) {
        if (nav->container()) {
            if (item != excludeOwner) {
                const QRectF vis = clippedSceneRect(item, m_window);
                if (!vis.isEmpty()) {
                    TargetGroup group;
                    group.item = item;
                    group.rect = vis;
                    group.isContainer = true;
                    collectContainerMembers(item, group.members);
                    if (!group.members.isEmpty())
                        out.push_back(std::move(group));
                }
            }
            return;
        }
        if (nav->target()) {
            if (item != excludeOwner) {
                const QRectF vis = clippedSceneRect(item, m_window);
                if (!vis.isEmpty()) {
                    TargetGroup group;
                    group.item = item;
                    group.rect = vis;
                    group.isContainer = false;
                    out.push_back(std::move(group));
                }
            }
            return;
        }
    }

    const QList<QQuickItem *> children = item->childItems();
    for (QQuickItem *child : children)
        collectGroups(child, excludeOwner, out);
}

void SpatialNav::alignHorizontalContainer(QQuickItem *container, qreal anchorX)
{
    auto *content = container->property("contentItem").value<QQuickItem *>();
    if (!content || !hasNamedMethod(container, "indexAt") || !hasNamedMethod(container, "itemAtIndex"))
        return;

    const QRectF viewRect = container->mapRectToScene(container->boundingRect());
    int bestIndex = -1;
    qreal bestDist = std::numeric_limits<qreal>::max();

    const QList<QQuickItem *> children = content->childItems();
    for (QQuickItem *child : children) {
        if (!isItemRenderable(child) || child->width() <= 0.0 || child->height() <= 0.0)
            continue;
        const int idx = indexAtPoint(container, child->x() + child->width() * 0.5, child->y() + child->height() * 0.5);
        if (idx < 0 || itemAtIndex(container, idx) != child)
            continue;
        const QRectF full = child->mapRectToScene(child->boundingRect());
        const qreal visLeft = std::max(full.left(), viewRect.left());
        const qreal visRight = std::min(full.right(), viewRect.right());
        if (visRight - visLeft < MinVisibleFraction * full.width())
            continue;
        const qreal dist = distanceToSpan(anchorX, full.left(), full.right())
                           + CenterTieBreakWeight * std::abs(anchorX - full.center().x());
        if (dist < bestDist) {
            bestDist = dist;
            bestIndex = idx;
        }
    }

    if (bestIndex >= 0)
        container->setProperty("currentIndex", bestIndex);
}

void SpatialNav::focusNode(const NodeRef &node)
{
    if (!node.isValid())
        return;
    QQuickItem *item = node.item;
    const NavAttached *nav = navOf(item);
    if (nav && nav->container()) {
        if (hasNamedMethod(item, "navFocus")) {
            QMetaObject::invokeMethod(item, "navFocus", Qt::DirectConnection, QVariant(node.row),
                                      QVariant(node.column));
            return;
        }
        // Focus BEFORE setting currentIndex so bindings guarded by `!activeFocus` (e.g. lyrics)
        // deactivate cleanly instead of fighting or breaking.
        item->forceActiveFocus();
        if (node.index >= 0)
            item->setProperty("currentIndex", node.index);
        return;
    }
    item->forceActiveFocus();
}

qreal SpatialNav::anchorFor(Direction dir, const QRectF &origin)
{
    if (isVertical(dir)) {
        if (!m_hasAnchorX) {
            m_anchorX = origin.center().x();
            m_hasAnchorX = true;
        }
        return m_anchorX;
    }
    if (!m_hasAnchorY) {
        m_anchorY = origin.center().y();
        m_hasAnchorY = true;
    }
    return m_anchorY;
}

void SpatialNav::updateAnchorAfterMove(Direction dir, const QRectF &landedRect)
{
    if (!landedRect.isValid())
        return;
    if (isVertical(dir)) {
        // Keep the X anchor across consecutive vertical moves (e.g. across full-width seekRow).
        m_hasAnchorY = false;
    } else {
        m_anchorX = landedRect.center().x();
        m_hasAnchorX = true;
    }
}

const SpatialNav::TargetGroup *SpatialNav::pickBestGroup(const QList<TargetGroup> &groups, const QRectF &origin,
                                                         const QRectF &spanRect, Direction dir, qreal anchor) const
{
    const TargetGroup *best = nullptr;
    qreal bestScore = std::numeric_limits<qreal>::max();

    for (const TargetGroup &group : groups) {
        const QRectF &b = group.rect;
        qreal primaryDist = 0.0;
        qreal perpDist = 0.0;
        qreal centerDist = 0.0;

        switch (dir) {
        case Direction::Down:
            if (b.top() < origin.bottom() - EdgeTolerance)
                continue;
            primaryDist = std::max<qreal>(0.0, b.top() - origin.bottom());
            perpDist = distanceToSpan(anchor, b.left(), b.right());
            centerDist = std::abs(anchor - b.center().x());
            break;
        case Direction::Up:
            if (b.bottom() > origin.top() + EdgeTolerance)
                continue;
            primaryDist = std::max<qreal>(0.0, origin.top() - b.bottom());
            perpDist = distanceToSpan(anchor, b.left(), b.right());
            centerDist = std::abs(anchor - b.center().x());
            break;
        case Direction::Right:
            if (b.left() < origin.right() - EdgeTolerance)
                continue;
            // Left/Right stay within vertically overlapping rows/columns (never jumping across
            // an unrelated bar above or below).
            if (b.bottom() <= spanRect.top() + EdgeTolerance || b.top() >= spanRect.bottom() - EdgeTolerance)
                continue;
            primaryDist = std::max<qreal>(0.0, b.left() - origin.right());
            perpDist = distanceToSpan(anchor, b.top(), b.bottom());
            centerDist = std::abs(anchor - b.center().y());
            break;
        case Direction::Left:
            if (b.right() > origin.left() + EdgeTolerance)
                continue;
            if (b.bottom() <= spanRect.top() + EdgeTolerance || b.top() >= spanRect.bottom() - EdgeTolerance)
                continue;
            primaryDist = std::max<qreal>(0.0, origin.left() - b.right());
            perpDist = distanceToSpan(anchor, b.top(), b.bottom());
            centerDist = std::abs(anchor - b.center().y());
            break;
        case Direction::None:
            continue;
        }

        const qreal score = primaryDist + PerpendicularWeight * perpDist + CenterTieBreakWeight * centerDist;
        if (score < bestScore) {
            bestScore = score;
            best = &group;
        }
    }
    return best;
}

const SpatialNav::Candidate *SpatialNav::pickBestMember(const QList<Candidate> &members, const QRectF &origin,
                                                        Direction dir, qreal anchor) const
{
    const Candidate *best = nullptr;
    qreal bestScore = std::numeric_limits<qreal>::max();

    for (const Candidate &cand : members) {
        const QRectF &b = cand.rect;
        qreal primaryDist = 0.0;
        qreal perpDist = 0.0;
        qreal centerDist = 0.0;

        switch (dir) {
        case Direction::Down:
            primaryDist = std::max<qreal>(0.0, b.top() - origin.bottom());
            perpDist = distanceToSpan(anchor, b.left(), b.right());
            centerDist = std::abs(anchor - b.center().x());
            break;
        case Direction::Up:
            primaryDist = std::max<qreal>(0.0, origin.top() - b.bottom());
            perpDist = distanceToSpan(anchor, b.left(), b.right());
            centerDist = std::abs(anchor - b.center().x());
            break;
        case Direction::Right:
            primaryDist = std::max<qreal>(0.0, b.left() - origin.right());
            perpDist = distanceToSpan(anchor, b.top(), b.bottom());
            centerDist = std::abs(anchor - b.center().y());
            break;
        case Direction::Left:
            primaryDist = std::max<qreal>(0.0, origin.left() - b.right());
            perpDist = distanceToSpan(anchor, b.top(), b.bottom());
            centerDist = std::abs(anchor - b.center().y());
            break;
        case Direction::None:
            continue;
        }

        const qreal score = primaryDist + PerpendicularWeight * perpDist + CenterTieBreakWeight * centerDist;
        if (score < bestScore) {
            bestScore = score;
            best = &cand;
        }
    }
    return best;
}

bool SpatialNav::navigate(Direction dir, bool autoRepeat)
{
    if (!m_window)
        return false;

    bool inModal = false;
    QQuickItem *scope = activeScope(&inModal);
    if (!scope)
        return false;

    const NodeRef originNode = currentNode();

    // Multi-step reversibility: unwind the trail when moving back in the opposite direction
    // (never unwinding a screen-edge wrap on a held key repeat).
    if (!m_trail.isEmpty()) {
        const JumpRecord &top = m_trail.back();
        if (top.isValid() && dir == opposite(top.direction) && originNode.sameAs(top.to)
            && isNodeVisibleInScope(top.from, scope)) {
            if (autoRepeat && top.wrapped)
                return false;
            const JumpRecord popped = m_trail.takeLast();
            m_navigating = true;
            focusNode(popped.from);
            m_navigating = false;
            m_hasAnchorX = popped.hadAnchorX;
            m_hasAnchorY = popped.hadAnchorY;
            m_anchorX = popped.anchorX;
            m_anchorY = popped.anchorY;
            return true;
        }
    }

    const QRectF originRect = nodeSceneRect(originNode);
    const QRectF spanRect = nodeSpanRect(originNode);
    if (!originRect.isValid())
        return false;

    const bool savedHasAnchorX = m_hasAnchorX;
    const bool savedHasAnchorY = m_hasAnchorY;
    const qreal savedAnchorX = m_anchorX;
    const qreal savedAnchorY = m_anchorY;

    const qreal anchor = anchorFor(dir, originRect);

    QList<TargetGroup> groups;
    collectGroups(scope, originNode.item, groups);

    QRectF searchOrigin = originRect;
    const TargetGroup *winnerGroup = pickBestGroup(groups, searchOrigin, spanRect, dir, anchor);

    // No candidate ahead: wrap over the screen edge only on a fresh press, never inside a modal.
    QList<TargetGroup> wrapGroups;
    bool wrapped = false;
    if (!winnerGroup && !autoRepeat && !inModal) {
        const bool canWrap = isVertical(dir) ? m_wrapY : m_wrapX;
        if (canWrap) {
            collectGroups(scope, nullptr, wrapGroups);
            for (TargetGroup &g : wrapGroups) {
                if (g.isContainer) {
                    g.members.erase(std::remove_if(g.members.begin(), g.members.end(),
                                                   [&originNode](const Candidate &c) {
                                                       return c.ref.sameAs(originNode);
                                                   }),
                                    g.members.end());
                }
            }
            wrapGroups.erase(std::remove_if(wrapGroups.begin(), wrapGroups.end(),
                                            [&originNode](const TargetGroup &g) {
                                                return (!g.isContainer && g.item == originNode.item)
                                                       || (g.isContainer && g.members.isEmpty());
                                            }),
                             wrapGroups.end());

            const qreal w = qreal(m_window->width());
            const qreal h = qreal(m_window->height());
            switch (dir) {
            case Direction::Down:
                searchOrigin = QRectF(originRect.left(), -2.0, originRect.width(), 1.0);
                break;
            case Direction::Up:
                searchOrigin = QRectF(originRect.left(), h + 1.0, originRect.width(), 1.0);
                break;
            case Direction::Right:
                searchOrigin = QRectF(-2.0, originRect.top(), 1.0, originRect.height());
                break;
            case Direction::Left:
                searchOrigin = QRectF(w + 1.0, originRect.top(), 1.0, originRect.height());
                break;
            case Direction::None:
                break;
            }
            winnerGroup = pickBestGroup(wrapGroups, searchOrigin, spanRect, dir, anchor);
            wrapped = (winnerGroup != nullptr);
        }
    }

    if (!winnerGroup)
        return false;

    NodeRef target;
    QRectF landedRect;
    if (winnerGroup->isContainer) {
        const Candidate *member = pickBestMember(winnerGroup->members, searchOrigin, dir, anchor);
        if (!member)
            return false;
        target = member->ref;
        landedRect = member->rect;
    } else {
        target = {winnerGroup->item, -1, -1, -1};
        landedRect = winnerGroup->rect;
    }

    if (m_trail.size() >= MaxTrailLength)
        m_trail.removeFirst();
    m_trail.push_back({originNode, target, dir, wrapped, savedHasAnchorX, savedHasAnchorY, savedAnchorX, savedAnchorY});
    m_navigating = true;
    focusNode(target);
    m_navigating = false;
    updateAnchorAfterMove(dir, landedRect);
    return true;
}
