#pragma once

#include <QObject>
#include <QPointer>
#include <QQuickItem>
#include <QVariantList>

namespace cj {

// The player's own cursor for a gamepad or a TV remote. The player's
// controls never take the keyboard focus (Space must pause), so the D-pad
// moves this ring instead: along the bar's buttons, up to the corner's and,
// on a TV, to the time bar; with a card open, through the card's rows.
// ControlBar.qml says what there is to walk and draws the ring on `item`.
class PlayerRing : public QObject
{
    Q_OBJECT
    // The control with the ring, or null.
    Q_PROPERTY(QQuickItem* item READ item NOTIFY itemChanged)
    Q_PROPERTY(QQuickItem* bar READ bar WRITE setBar NOTIFY layoutChanged)
    // The bar's buttons in their order, and the ones outside it that come
    // after its last (Back and Close in the corner, a phone's top row).
    // Hidden and disabled ones are passed over.
    Q_PROPERTY(QVariantList buttons READ buttons WRITE setButtons NOTIFY layoutChanged)
    Q_PROPERTY(QVariantList cornerButtons READ cornerButtons WRITE setCornerButtons NOTIFY layoutChanged)
    // The open card, or null, and the name of what is open ("" for nothing).
    Q_PROPERTY(QQuickItem* panel READ panel WRITE setPanel NOTIFY layoutChanged)
    Q_PROPERTY(QString openPanel READ openPanel WRITE setOpenPanel NOTIFY layoutChanged)
    // Up from the bar's buttons stops on the time bar, where left and right
    // jump; Down goes back to the same button (a TV; Tomer, 2026-12-25;
    // Settings > Misc can turn it off).
    Q_PROPERTY(QQuickItem* seekBar READ seekBar WRITE setSeekBar NOTIFY layoutChanged)
    Q_PROPERTY(bool stopsOnSeekBar MEMBER m_stopsOnSeekBar NOTIFY layoutChanged)

public:
    using QObject::QObject;

    QQuickItem* item() const { return m_item; }
    QQuickItem* bar() const { return m_bar; }
    void setBar(QQuickItem* bar);
    QVariantList buttons() const { return toQml(m_buttons); }
    void setButtons(const QVariantList& list) { m_buttons = fromQml(list); emit layoutChanged(); }
    QVariantList cornerButtons() const { return toQml(m_cornerButtons); }
    void setCornerButtons(const QVariantList& list) { m_cornerButtons = fromQml(list); emit layoutChanged(); }
    QQuickItem* panel() const { return m_panel; }
    void setPanel(QQuickItem* panel) { m_panel = panel; emit layoutChanged(); }
    QQuickItem* seekBar() const { return m_seekBar; }
    void setSeekBar(QQuickItem* seekBar) { m_seekBar = seekBar; emit layoutChanged(); }
    QString openPanel() const { return m_openPanel; }
    void setOpenPanel(const QString& name);

    // The D-pad: "left", "right", "up" or "down". A slider with the ring
    // moves a step sideways; else the ring goes to the nearest control that
    // way. False when there is none.
    Q_INVOKABLE bool walk(const QString& way) { return slide(way) || move(way); }
    Q_INVOKABLE bool move(const QString& way);
    // A or OK: presses the control with the ring. False when there is no ring.
    Q_INVOKABLE bool press();
    Q_INVOKABLE void set(QQuickItem* item);
    Q_INVOKABLE void clear();

signals:
    void itemChanged();
    void layoutChanged();
    // Left or right on the time bar: jump by this many seconds.
    void jumpWanted(int seconds);

private:
    // Controls can go at any time (a phone's row, a card's list): each is
    // held by a pointer that turns null then.
    using Items = QList<QPointer<QQuickItem>>;
    static Items fromQml(const QVariantList& list);
    static QVariantList toQml(const Items& items);
    static QList<QQuickItem*> pressable(const Items& items);

    bool slide(const QString& way);
    void setItem(QQuickItem* item);
    void restore();
    void reveal();
    QRectF place(const QQuickItem* item) const;

    QPointer<QQuickItem> m_item;
    QPointer<QQuickItem> m_bar;
    QPointer<QQuickItem> m_seekBar;
    QPointer<QQuickItem> m_panel;
    Items m_buttons;
    Items m_cornerButtons;
    QString m_openPanel;
    bool m_stopsOnSeekBar = false;
    // Where the ring is among a card's rows, or -1. The rows can be made
    // again under it (the list changed): it then comes back to the same place.
    qsizetype m_slot = -1;
    // A press while the bar still fades in (it counts as hidden until its
    // opacity leaves 0): done once it shows.
    QString m_pending;
    QPointer<QQuickItem> m_seekReturn;    // the button Up left for the time bar
    // A card the ring opened gives it back to its button when it closes, so
    // B goes: card, ring, bar, video (as on a TV).
    QPointer<QQuickItem> m_panelReturn;
};

} // namespace cj
