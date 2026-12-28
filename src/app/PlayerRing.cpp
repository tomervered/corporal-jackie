#include "PlayerRing.h"

#include "Assign.h"

#include <algorithm>
#include <cmath>
#include <limits>
#include <utility>

namespace cj {

namespace {

// The buttons and sliders that show under `item`, in tree order. In C++: a
// walk over `children` in QML came back with holes on CI's engine.
void collect(QQuickItem* item, QList<QQuickItem*>& out)
{
    if (!item->isVisible() || item->opacity() <= 0)
        return;
    if ((item->inherits("QQuickAbstractButton") || item->inherits("QQuickSlider")) && item->isEnabled()
        && item->width() > 0) {
        out.append(item);
        return;
    }
    const auto children = item->childItems();
    for (QQuickItem* child : children)
        collect(child, out);
}

QList<QQuickItem*> rowsOf(QQuickItem* panel)
{
    QList<QQuickItem*> out;
    collect(panel, out);
    return out;
}

// Where the ring starts on the bar: on Play, or on the first button.
QQuickItem* startOf(const QList<QQuickItem*>& buttons)
{
    const auto play = std::find_if(buttons.begin(), buttons.end(), [](const QQuickItem* b) {
        return b->objectName() == QLatin1String("playPause") || b->objectName() == QLatin1String("tvPlayPause");
    });
    return play != buttons.end() ? *play : buttons.first();
}

} // namespace

PlayerRing::Items PlayerRing::fromQml(const QVariantList& list)
{
    Items items;
    for (const QVariant& v : list)
        if (auto* item = qobject_cast<QQuickItem*>(v.value<QObject*>()))
            items.append(item);
    return items;
}

QVariantList PlayerRing::toQml(const Items& items)
{
    QVariantList list;
    for (const auto& item : items)
        list.append(QVariant::fromValue(item.data()));
    return list;
}

// The ones that can be pressed now.
QList<QQuickItem*> PlayerRing::pressable(const Items& items)
{
    QList<QQuickItem*> out;
    for (const auto& item : items)
        if (item && item->isVisible() && item->isEnabled() && item->width() > 0)
            out.append(item);
    return out;
}

void PlayerRing::setBar(QQuickItem* bar)
{
    if (m_bar)
        m_bar->disconnect(this);
    m_bar = bar;
    if (bar)
        connect(bar, &QQuickItem::visibleChanged, this, [this] {
            if (m_bar->isVisible() && !m_pending.isEmpty())
                move(std::exchange(m_pending, {}));
        });
    emit layoutChanged();
}

void PlayerRing::setOpenPanel(const QString& name)
{
    if (!assign(m_openPanel, name))
        return;
    QQuickItem* back = name.isEmpty() && m_panelReturn && m_panelReturn->isVisible() ? m_panelReturn.data() : nullptr;
    m_panelReturn.clear();
    clear();
    if (back)
        setItem(back);
    emit layoutChanged();
}

void PlayerRing::setItem(QQuickItem* item)
{
    if (m_item == item)
        return;
    if (m_item)
        disconnect(m_item, &QObject::destroyed, this, nullptr);
    m_item = item;
    if (item)
        connect(item, &QObject::destroyed, this, [this] {
            m_item.clear();
            emit itemChanged();
            QMetaObject::invokeMethod(this, &PlayerRing::restore, Qt::QueuedConnection);
        });
    emit itemChanged();
}

void PlayerRing::set(QQuickItem* item)
{
    setItem(item);
    m_slot = item && m_panel ? rowsOf(m_panel).indexOf(item) : -1;
}

void PlayerRing::clear()
{
    m_slot = -1;
    setItem(nullptr);
}

// The card's rows were made again: back to the same place among them.
void PlayerRing::restore()
{
    if (m_item || m_slot < 0 || !m_panel)
        return;
    if (const QList<QQuickItem*> rows = rowsOf(m_panel); !rows.isEmpty())
        setItem(rows.at(std::min(m_slot, rows.size() - 1)));
}

QRectF PlayerRing::place(const QQuickItem* item) const
{
    return {item->mapToItem(m_bar, QPointF()), item->size()};
}

bool PlayerRing::move(const QString& way)
{
    if (!m_bar)
        return false;
    if (!m_bar->isVisible()) {
        m_pending = way;
        return true;
    }
    const bool left = way == QLatin1String("left"), right = way == QLatin1String("right");
    const bool up = way == QLatin1String("up"), down = way == QLatin1String("down");
    const QList<QQuickItem*> corner = m_panel ? QList<QQuickItem*>() : pressable(m_cornerButtons);
    const QList<QQuickItem*> buttons = m_panel ? rowsOf(m_panel) : pressable(m_buttons);
    QList<QQuickItem*> targets = buttons + corner;
    if (targets.isEmpty())
        return false;

    if (!m_panel && m_stopsOnSeekBar && m_seekBar && m_seekBar->isVisible()) {
        if (up && m_buttons.contains(m_item)) {
            m_seekReturn = m_item;
            set(m_seekBar);
            return true;
        }
        if (m_item == m_seekBar) {
            if (down) {
                set(m_seekReturn && m_seekReturn->isVisible() ? m_seekReturn.data() : startOf(targets));
                return true;
            }
            targets.append(m_seekBar);
        }
    }
    if (!targets.contains(m_item.data())) {
        set(m_panel ? targets.first() : startOf(targets));
        reveal();
        return true;
    }

    // The corner's Back and Close sit far above the bar: right past the
    // bar's last button goes to Back, then Close; left from Back comes back
    // to the bar's last button.
    if (const qsizetype at = corner.indexOf(m_item.data()); at >= 0 && (left || right)) {
        const qsizetype next = at + (left ? -1 : 1);
        if (next >= corner.size() || (next < 0 && buttons.isEmpty()))
            return false;
        set(next >= 0 ? corner[next]
                      : *std::max_element(buttons.begin(), buttons.end(), [this](const QQuickItem* a, const QQuickItem* b) {
                            return place(a).x() < place(b).x();
                        }));
        return true;
    }

    // The nearest target that way, its sideways offset counted three times.
    // Up and down, that offset is the gap between the two: a card's rows are
    // as wide as the card, so all of a row is under a tab above it, wherever
    // its middle is. The middles only choose between equals.
    const QRectF here = place(m_item);
    QQuickItem* best = nullptr;
    double least = std::numeric_limits<double>::infinity();
    for (QQuickItem* target : std::as_const(targets)) {
        if (target == m_item || ((left || right) && corner.contains(target)))
            continue;
        const QRectF there = place(target);
        const QPointF d = there.center() - here.center();
        const double along = left ? -d.x() : right ? d.x() : up ? -d.y() : d.y();
        const double side = left || right
            ? std::abs(d.y())
            : std::max({0.0, there.left() - here.right(), here.left() - there.right()}) + std::abs(d.x()) / 100;
        const double cost = along + side * 3;
        if (along > 1 && cost < least) {
            least = cost;
            best = target;
        }
    }
    if (!best && right && !corner.isEmpty())
        best = corner.first();
    if (!best)
        return false;
    set(best);
    reveal();
    return true;
}

// A row below a card's fold scrolls up into view.
void PlayerRing::reveal()
{
    for (QQuickItem* p = m_item ? m_item->parentItem() : nullptr; p && p != m_bar; p = p->parentItem()) {
        if (!p->inherits("QQuickFlickable"))
            continue;
        const double y = m_item->mapToItem(p->property("contentItem").value<QQuickItem*>(), QPointF()).y();
        const double top = p->property("contentY").toDouble(), below = y + m_item->height() - p->height();
        if (y < top)
            p->setProperty("contentY", y);
        else if (below > top)
            p->setProperty("contentY", std::min(below, std::max(0.0, p->property("contentHeight").toDouble() - p->height())));
        return;
    }
}

bool PlayerRing::press()
{
    if (!m_item)
        return false;
    if (m_item->inherits("QQuickSlider"))
        return true;   // left and right move it
    const QPointer<QQuickItem> pressed = m_item;
    const QString before = m_openPanel;
    if (pressed->property("checkable").toBool())
        QMetaObject::invokeMethod(pressed, "toggle");
    QMetaObject::invokeMethod(pressed, "clicked");
    if (!m_openPanel.isEmpty() && m_openPanel != before)
        m_panelReturn = pressed;
    return true;
}

bool PlayerRing::slide(const QString& way)
{
    const bool left = way == QLatin1String("left");
    if (!m_item || !m_item->inherits("QQuickSlider") || (!left && way != QLatin1String("right"))
        || m_item->property("orientation").toInt() == Qt::Vertical)
        return false;
    if (m_item == m_seekBar) {
        // 10 seconds a press, as the remote does with the bar hidden.
        emit jumpWanted(left ? -10 : 10);
        return true;
    }
    QMetaObject::invokeMethod(m_item, left ? "decrease" : "increase");
    QMetaObject::invokeMethod(m_item, "moved");
    return true;
}

} // namespace cj
