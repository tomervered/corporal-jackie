#pragma once

#include <QElapsedTimer>
#include <QHash>
#include <QKeyEvent>
#include <QObject>
#include <QPointer>
#include <QPointF>
#include <QQuickItem>
#include <QQuickWindow>
#include <QString>
#include <QTimer>

#include <array>

namespace cj {

// One place where every way of steering the app arrives: a gamepad (SDL3 on
// the desktop, Android's own events on a phone or TV), a TV remote's D-pad,
// the keyboard and the mouse. It turns gamepad buttons into actions for the
// page or the player, keeps "focus mode" (a gamepad, remote or arrow key was
// used last, so a focus ring shows; the mouse or a touch ends it), and moves
// the focus to the nearest control in a direction when the focused control
// has nowhere to go (docs/CONTROLLERS.md).
class InputRouter : public QObject
{
    Q_OBJECT
    // A gamepad is plugged in or paired. The pages show button hints only then
    // (a TV remote shows none; Tomer, 2026-12-13).
    Q_PROPERTY(bool gamepadConnected READ gamepadConnected NOTIFY gamepadsChanged)
    Q_PROPERTY(QString gamepadName READ gamepadName NOTIFY gamepadsChanged)
    // This build can read gamepads (SDL3 on the desktop; always on Android).
    Q_PROPERTY(bool gamepadSupport READ gamepadSupport CONSTANT)
    // The last input was a gamepad, a remote or an arrow key: the focused
    // control shows its ring. The mouse, a touch or a wheel turns it off.
    Q_PROPERTY(bool focusMode READ focusMode WRITE setFocusMode NOTIFY focusModeChanged)
    // An Android TV (or a TV box): the pages get their TV layout, top tabs.
    // Writable for tests and the picture tool.
    Q_PROPERTY(bool tvDevice READ tvDevice WRITE setTvDevice NOTIFY tvDeviceChanged)
    // "browse" (the pages) or "player" (the video). Main.qml sets it.
    Q_PROPERTY(QString context READ context WRITE setContext NOTIFY contextChanged)
    // Where the arrow keys move the focus among (the pages). Main.qml sets it.
    Q_PROPERTY(QQuickItem* focusRoot READ focusRoot WRITE setFocusRoot NOTIFY focusRootChanged)

public:
    enum Button {
        A, B, X, Y, LB, RB, LT, RT, Up, Down, Left, Right, View, Menu, LeftStick, RightStick,
        ButtonCount
    };
    Q_ENUM(Button)
    enum Axis { LeftX, LeftY, RightX, RightY, TriggerLeft, TriggerRight, AxisCount };
    Q_ENUM(Axis)

    explicit InputRouter(QObject* parent = nullptr);
    ~InputRouter() override;

    // Watches this window's keys, mouse and touches (focus mode, the arrow
    // keys' fallback) and starts reading gamepads.
    Q_INVOKABLE void attach(QQuickWindow* window);

    bool gamepadConnected() const { return m_gamepads > 0; }
    QString gamepadName() const { return m_gamepadName; }
    bool gamepadSupport() const;
    bool focusMode() const { return m_focusMode; }
    void setFocusMode(bool on);
    bool tvDevice() const { return m_tvDevice; }
    void setTvDevice(bool on);
    // Android's Back (a TV remote's Back button, a phone's back gesture) goes
    // back in the app, as a gamepad's B does (Preferences::remoteBack).
    void setRemoteBack(bool on) { m_remoteBack = on; }
    QString context() const { return m_context; }
    void setContext(const QString& context);
    QQuickItem* focusRoot() const;
    void setFocusRoot(QQuickItem* item);

    // What a button does where (the maps Tomer picked, 2026-12-13). Empty
    // for a button with no job there.
    static QString actionFor(const QString& context, Button button);
    // Buttons that repeat while held: the D-pad, the left stick and the
    // triggers (a list scrolls on, the player keeps jumping).
    static bool repeats(Button button);

    // From the gamepad readers (SDL3, Android), on the GUI thread. Tests call
    // them too.
    Q_INVOKABLE void press(cj::InputRouter::Button button, bool down);
    void axis(Axis axis, double value);
    void setGamepads(int count, const QString& name);

    // Moves the focus to the nearest control the way of an arrow key, inside focusRoot, or inside the open pop-up. Returns
    // false when there is none that way.
    bool moveFocus(int arrow);
    // Gives the focus to the first control of focusRoot when nothing there
    // has it (a gamepad picked up after the mouse).
    Q_INVOKABLE bool focusFirst();
    // LT / RT in the pages: scrolls the page a screen up (-1) or down (1)
    // and puts the focus on the control nearest where it was on screen.
    Q_INVOKABLE bool pageMove(int step);

signals:
    // A gamepad button's job that is not a key: "nextPage", "prevPage",
    // "pageUp", "pageDown", "search", and every job in the player.
    // repeat counts the held repeats (0 on the press).
    void action(const QString& name, int repeat);
    void gamepadsChanged();
    void focusModeChanged();
    void tvDeviceChanged();
    void contextChanged();
    void focusRootChanged();

protected:
    bool eventFilter(QObject* watched, QEvent* event) override;

private:
    // Keys the window gets; each is true when the key is done with.
    bool keyEvent(const QKeyEvent& key, bool down);
    bool backKey(const QKeyEvent& key, bool down);
    bool remoteKeyInPlayer(const QKeyEvent& key, bool down);
    bool keyDown(const QKeyEvent& key);
    void pressFromRemote(Button button, bool down);
    void fire(Button button, int repeat);
    bool sendKey(int key);
    bool arrowKey(int key, Qt::KeyboardModifiers modifiers);
    void light(QQuickItem* item);
    void reveal(QQuickItem* item);
    bool inPlayer() const { return m_context == QLatin1String("player"); }
    void pollGamepads();

    QPointer<QQuickWindow> m_window;
    // The window the filter is on, compared as a plain QObject: while the
    // window is torn down it is no longer a QQuickWindow (UBSan).
    QObject* m_watched = nullptr;
    QPointer<QQuickItem> m_focusRoot;
    QString m_context = QStringLiteral("browse");
    QString m_gamepadName;
    int m_gamepads = 0;
    bool m_focusMode = false;
    bool m_tvDevice = false;
    bool m_remoteBack = true;
    bool m_resending = false;
    QPointF m_lastMouse{-1, -1};

    // Held buttons and their repeats.
    std::array<bool, ButtonCount> m_down{};
    Button m_held = ButtonCount;
    int m_heldRepeats = 0;
    QTimer m_repeat;
    // OK / A held on the pages (Tomer, 2026-12-14): Menu instead of
    // Return, for a card's options (Remove from Continue Watching).
    QTimer m_selectHold;
    bool m_selectHeld = false;
    void selectDown();
    void selectUp();
    // The sticks' and triggers' own "pressed" state, with hysteresis.
    std::array<double, AxisCount> m_axes{};
    // The player's right stick (Tomer, 2026-12-14): sideways jumps 10 s,
    // up and down the volume; one step per push, then on while held.
    QString m_rightAction;
    int m_rightRepeats = 0;
    QTimer m_rightRepeat;
    void rightStick();
    // The last press came from a TV remote's keys, not a gamepad: in the
    // player its left and right jump the time while the bar is hidden.
    bool m_fromRemote = false;
    bool m_lastFromRemote = false;

    // SDL3 (desktop): read on a timer, fast while a gamepad is there.
    struct Sdl;
    Sdl* m_sdl = nullptr;
    QTimer m_poll;
};

} // namespace cj
