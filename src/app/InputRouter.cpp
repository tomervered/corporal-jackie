#include "InputRouter.h"

#include "Logging.h"

#include <QCoreApplication>
#include <QGuiApplication>
#include <QJSValue>
#include <QKeyEvent>
#include <QMouseEvent>
#include <QQuickItem>
#include <QQuickWindow>

#include <cmath>
#include <limits>

#ifdef CJ_HAVE_SDL3
#include <SDL3/SDL.h>
#endif

#ifdef Q_OS_ANDROID
#include <QJniEnvironment>
#include <QJniObject>
#endif

namespace cj {

namespace {

// OK held this long on the pages opens a card's options (Key_Menu).
constexpr int kSelectHoldMs = 600;
// Held buttons repeat after this long, then this often.
constexpr int kRepeatDelayMs = 400;
constexpr int kRepeatEveryMs = 110;
// A stick counts as pushed past this, and let go under the second
// (hysteresis, so a stick resting near the line does not flicker).
constexpr double kStickOn = 0.55;
constexpr double kStickOff = 0.35;
constexpr double kTriggerOn = 0.5;
constexpr double kTriggerOff = 0.3;

InputRouter* g_router = nullptr;   // for the Android callbacks

int arrowOf(const QString& direction)
{
    if (direction == QLatin1String("up"))
        return Qt::Key_Up;
    if (direction == QLatin1String("down"))
        return Qt::Key_Down;
    if (direction == QLatin1String("left"))
        return Qt::Key_Left;
    return Qt::Key_Right;
}

QString directionOf(int key)
{
    switch (key) {
    case Qt::Key_Up: return QStringLiteral("up");
    case Qt::Key_Down: return QStringLiteral("down");
    case Qt::Key_Left: return QStringLiteral("left");
    default: return QStringLiteral("right");
    }
}

// The parent that hides its controls on purpose but keeps them working
// (`focusWhileHidden`: a TV Settings row shows its value in words, its
// switch or drop-down sits there unseen and still takes OK), or null.
const QQuickItem* hiddenOnPurpose(const QQuickItem* item)
{
    for (const QQuickItem* p = item; p; p = p->parentItem())
        if (p->opacity() <= 0.01 && p->property("focusWhileHidden").toBool())
            return p;
    return nullptr;
}

// Shown on screen: itself and every parent visible, none fully see-through
// (but for a parent that hides its controls on purpose, as above).
bool shown(const QQuickItem* item)
{
    if (!item->isVisible() || !item->isEnabled() || item->width() < 2 || item->height() < 2)
        return false;
    for (const QQuickItem* p = item; p; p = p->parentItem())
        if (p->opacity() <= 0.01 && !p->property("focusWhileHidden").toBool())
            return false;
    return true;
}

// Where a control is on screen. One hidden on purpose stands for the whole
// row it is in (what the eye sees lit), so the arrows go row by row.
QRectF sceneRect(const QQuickItem* item)
{
    if (const QQuickItem* hidden = hiddenOnPurpose(item); hidden && hidden->parentItem())
        item = hidden->parentItem();
    return item->mapRectToScene(QRectF(0, 0, item->width(), item->height()));
}

bool isAncestor(const QQuickItem* ancestor, const QQuickItem* item)
{
    for (const QQuickItem* p = item ? item->parentItem() : nullptr; p; p = p->parentItem())
        if (p == ancestor)
            return true;
    return false;
}

// The control that has the focus: the item itself, or the list or button
// it is part of (a list's entry has the focus, the list is the control).
QQuickItem* controlOf(QQuickItem* item)
{
    for (QQuickItem* p = item; p; p = p->parentItem())
        if (p->activeFocusOnTab())
            return p;
    return nullptr;
}

// Focus to a control as Tab gives it (its ring shows). A list with no
// entry picked yet starts at its first, so something is lit.
void giveFocus(QQuickItem* item)
{
    item->forceActiveFocus(Qt::TabFocusReason);
    const QVariant index = item->property("currentIndex");
    if (index.isValid() && index.toInt() < 0 && item->property("count").toInt() > 0)
        item->setProperty("currentIndex", 0);
}

void collect(QQuickItem* item, QList<QQuickItem*>& out)
{
    if (!item->isVisible())
        return;
    if (item->activeFocusOnTab() && shown(item))
        out.append(item);
    const auto children = item->childItems();
    for (QQuickItem* child : children)
        collect(child, out);
}

void collectPressables(QQuickItem* item, QList<QQuickItem*>& out)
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
        collectPressables(child, out);
}

// The control's own spot: a list's current entry, not the whole list.
QRectF originOf(QQuickItem* item)
{
    if (auto* current = item->property("currentItem").value<QQuickItem*>(); current && current->isVisible())
        return sceneRect(current);
    return sceneRect(item);
}

// A group that keeps one of its controls current (Settings' categories, the
// side bar, the TV's tabs) names it in a `focusEntry()` function: coming
// into the group from outside lands there, not on whichever control happens
// to sit nearest (Tomer, 2026-12-14: up from Picture's rows lit Torrents,
// the tab above them, and opened it). A group with `focusSelected` set
// lands on its control whose `selected` is on (the side bar, the TV's tabs:
// found here, as a walk over a Row's children in QML came back with holes
// on CI's engine).
QQuickItem* entryOf(QQuickItem* group, const QList<QQuickItem*>& candidates)
{
    if (group->property("focusSelected").toBool()) {
        for (QQuickItem* item : candidates)
            if (isAncestor(group, item) && item->property("selected").toBool())
                return item;
        return nullptr;
    }
    if (group->metaObject()->indexOfMethod("focusEntry()") < 0)
        return nullptr;
    QVariant out;
    if (!QMetaObject::invokeMethod(group, "focusEntry", Q_RETURN_ARG(QVariant, out)))
        return nullptr;
    // An untyped QML function's answer: a QVariant with the item, or (older
    // Qt, as on Linux CI) a QJSValue around it.
    QObject* object = out.metaType() == QMetaType::fromType<QJSValue>() ? out.value<QJSValue>().toQObject()
                                                                       : out.value<QObject*>();
    auto* entry = qobject_cast<QQuickItem*>(object);
    return entry && entry->activeFocusOnTab() && shown(entry) ? entry : nullptr;
}

// How far a candidate is that way; infinity when it is not that way at all.
double score(const QRectF& from, const QRectF& to, const QString& direction)
{
    double primary = 0, gapLow = 0, gapHigh = 0;
    const double slack = 2;
    if (direction == QLatin1String("down")) {
        if (to.center().y() <= from.center().y() + slack || to.top() < from.top() + slack)
            return std::numeric_limits<double>::infinity();
        primary = std::max(0.0, to.top() - from.bottom());
        gapLow = from.left() - to.right();
        gapHigh = to.left() - from.right();
    } else if (direction == QLatin1String("up")) {
        if (to.center().y() >= from.center().y() - slack || to.bottom() > from.bottom() - slack)
            return std::numeric_limits<double>::infinity();
        primary = std::max(0.0, from.top() - to.bottom());
        gapLow = from.left() - to.right();
        gapHigh = to.left() - from.right();
    } else if (direction == QLatin1String("right")) {
        if (to.center().x() <= from.center().x() + slack || to.left() < from.left() + slack)
            return std::numeric_limits<double>::infinity();
        primary = std::max(0.0, to.left() - from.right());
        gapLow = from.top() - to.bottom();
        gapHigh = to.top() - from.bottom();
    } else {
        if (to.center().x() >= from.center().x() - slack || to.right() > from.right() - slack)
            return std::numeric_limits<double>::infinity();
        primary = std::max(0.0, from.left() - to.right());
        gapLow = from.top() - to.bottom();
        gapHigh = to.top() - from.bottom();
    }
    const double off = std::max(0.0, std::max(gapLow, gapHigh));   // 0 when side by side
    const bool vertical = direction == QLatin1String("up") || direction == QLatin1String("down");
    const double centres = vertical ? std::abs(to.center().x() - from.center().x()) : std::abs(to.center().y() - from.center().y());
    // Left and right stay in the row: anything beside the control, however
    // far, beats anything above or below it, however near (Tomer,
    // 2026-12-15: Left from Discover's Add-on box went up to the Discover
    // tab, past Series). With nothing beside it, the nearest elsewhere.
    const double offRow = !vertical && off > 0 ? 1e5 : 0;
    return offRow + primary + off * 3 + centres * 0.05;
}

} // namespace

// --- SDL3 ---------------------------------------------------------------------

struct InputRouter::Sdl
{
#ifdef CJ_HAVE_SDL3
    QHash<SDL_JoystickID, SDL_Gamepad*> pads;
#endif
};

#ifdef CJ_HAVE_SDL3
namespace {
bool buttonOf(Uint8 sdl, InputRouter::Button& out)
{
    switch (sdl) {
    case SDL_GAMEPAD_BUTTON_SOUTH: out = InputRouter::A; return true;
    case SDL_GAMEPAD_BUTTON_EAST: out = InputRouter::B; return true;
    case SDL_GAMEPAD_BUTTON_WEST: out = InputRouter::X; return true;
    case SDL_GAMEPAD_BUTTON_NORTH: out = InputRouter::Y; return true;
    case SDL_GAMEPAD_BUTTON_LEFT_SHOULDER: out = InputRouter::LB; return true;
    case SDL_GAMEPAD_BUTTON_RIGHT_SHOULDER: out = InputRouter::RB; return true;
    case SDL_GAMEPAD_BUTTON_DPAD_UP: out = InputRouter::Up; return true;
    case SDL_GAMEPAD_BUTTON_DPAD_DOWN: out = InputRouter::Down; return true;
    case SDL_GAMEPAD_BUTTON_DPAD_LEFT: out = InputRouter::Left; return true;
    case SDL_GAMEPAD_BUTTON_DPAD_RIGHT: out = InputRouter::Right; return true;
    case SDL_GAMEPAD_BUTTON_BACK: out = InputRouter::View; return true;
    case SDL_GAMEPAD_BUTTON_START: out = InputRouter::Menu; return true;
    case SDL_GAMEPAD_BUTTON_LEFT_STICK: out = InputRouter::LeftStick; return true;
    case SDL_GAMEPAD_BUTTON_RIGHT_STICK: out = InputRouter::RightStick; return true;
    default: return false;
    }
}
} // namespace
#endif

// --- Android ------------------------------------------------------------------

#ifdef Q_OS_ANDROID
namespace {
// JackieActivity (packaging/android/src) calls these on Android's main thread;
// they hop to the GUI thread.
void JNICALL androidButton(JNIEnv*, jclass, jint button, jboolean down)
{
    if (!g_router || button < 0 || button >= InputRouter::ButtonCount)
        return;
    QMetaObject::invokeMethod(g_router, [button, down] {
        if (g_router)
            g_router->press(static_cast<InputRouter::Button>(button), down);
    }, Qt::QueuedConnection);
}
void JNICALL androidAxis(JNIEnv*, jclass, jint axis, jfloat value)
{
    if (!g_router || axis < 0 || axis >= InputRouter::AxisCount)
        return;
    QMetaObject::invokeMethod(g_router, [axis, value] {
        if (g_router)
            g_router->axis(static_cast<InputRouter::Axis>(axis), value);
    }, Qt::QueuedConnection);
}
void JNICALL androidGamepads(JNIEnv* env, jclass, jint count, jstring name)
{
    if (!g_router)
        return;
    const char* chars = name ? env->GetStringUTFChars(name, nullptr) : nullptr;
    const QString text = chars ? QString::fromUtf8(chars) : QString();
    if (chars)
        env->ReleaseStringUTFChars(name, chars);
    QMetaObject::invokeMethod(g_router, [count, text] {
        if (g_router)
            g_router->setGamepads(count, text);
    }, Qt::QueuedConnection);
}

void registerAndroidNatives()
{
    static bool done = false;
    if (done)
        return;
    done = true;
    const JNINativeMethod methods[] = {
        {"nativeButton", "(IZ)V", reinterpret_cast<void*>(androidButton)},
        {"nativeAxis", "(IF)V", reinterpret_cast<void*>(androidAxis)},
        {"nativeGamepads", "(ILjava/lang/String;)V", reinterpret_cast<void*>(androidGamepads)},
    };
    QJniEnvironment env;
    if (!env.registerNativeMethods("com/tomervered/corporaljackie/JackieActivity", methods, 3))
        qCWarning(lcApp) << "Gamepad hook not found in the APK; gamepads work as keys only";
    // The activity counts the gamepads already there once the hook is in.
    QJniObject::callStaticMethod<void>("com/tomervered/corporaljackie/JackieActivity", "nativesReady");
}

bool androidTv()
{
    const QJniObject context = QNativeInterface::QAndroidApplication::context();
    if (!context.isValid())
        return false;
    // UiModeManager.getCurrentModeType() == UI_MODE_TYPE_TELEVISION, or a
    // device that says it has the TV home screen (leanback).
    const QJniObject uiMode = context.callObjectMethod("getSystemService", "(Ljava/lang/String;)Ljava/lang/Object;",
                                                       QJniObject::fromString(QStringLiteral("uimode")).object());
    if (uiMode.isValid() && uiMode.callMethod<jint>("getCurrentModeType") == 4)
        return true;
    const QJniObject pm = context.callObjectMethod("getPackageManager", "()Landroid/content/pm/PackageManager;");
    return pm.isValid() && pm.callMethod<jboolean>("hasSystemFeature", "(Ljava/lang/String;)Z",
                                                  QJniObject::fromString(QStringLiteral("android.software.leanback")).object());
}
} // namespace
#endif

// --- The router -------------------------------------------------------------------

InputRouter::InputRouter(QObject* parent) : QObject(parent)
{
    g_router = this;
    m_repeat.setInterval(kRepeatDelayMs);
    connect(&m_repeat, &QTimer::timeout, this, [this] {
        if (m_held == ButtonCount)
            return;
        m_repeat.setInterval(kRepeatEveryMs);
        fire(m_held, ++m_heldRepeats);
    });
    connect(&m_poll, &QTimer::timeout, this, &InputRouter::pollGamepads);
    connect(&m_rightRepeat, &QTimer::timeout, this, [this] {
        if (m_rightAction.isEmpty() || m_context != QLatin1String("player")) {
            m_rightRepeat.stop();
            return;
        }
        emit action(m_rightAction, ++m_rightRepeats);
    });
    m_selectHold.setSingleShot(true);
    m_selectHold.setInterval(kSelectHoldMs);
    connect(&m_selectHold, &QTimer::timeout, this, [this] {
        m_selectHeld = true;
        sendKey(Qt::Key_Menu);
    });
    if (qEnvironmentVariableIntValue("CJ_TV_LAYOUT") == 1)
        m_tvDevice = true;
#ifdef Q_OS_ANDROID
    m_tvDevice = m_tvDevice || androidTv();
    registerAndroidNatives();
#endif
}

InputRouter::~InputRouter()
{
    if (g_router == this)
        g_router = nullptr;
#ifdef CJ_HAVE_SDL3
    if (m_sdl) {
        for (SDL_Gamepad* pad : std::as_const(m_sdl->pads))
            SDL_CloseGamepad(pad);
        SDL_QuitSubSystem(SDL_INIT_GAMEPAD);
        delete m_sdl;
    }
#endif
}

bool InputRouter::gamepadSupport() const
{
#if defined(CJ_HAVE_SDL3) || defined(Q_OS_ANDROID)
    return true;
#else
    return false;
#endif
}

void InputRouter::attach(QQuickWindow* window)
{
    if (m_window)
        m_window->removeEventFilter(this);
    m_window = window;
    m_watched = window;
    if (window) {
        window->installEventFilter(this);
        connect(window, &QObject::destroyed, this, [this] { m_watched = nullptr; });
    }
#ifdef CJ_HAVE_SDL3
    // Tests and the picture tool have no use for gamepads.
    if (!m_sdl && window && qEnvironmentVariableIntValue("CJ_NO_GAMEPAD") != 1) {
        // Qt's own message loop serves SDL's Windows input, so SDL needs no
        // thread or window of its own (a second window showed in the taskbar).
        SDL_SetHint(SDL_HINT_JOYSTICK_ALLOW_BACKGROUND_EVENTS, "1");
        if (SDL_InitSubSystem(SDL_INIT_GAMEPAD)) {
            m_sdl = new Sdl;
            // A pad that was there before the app started sends no "added"
            // event: open the ones SDL already knows (Tomer, 2026-12-13).
            int known = 0;
            if (SDL_JoystickID* ids = SDL_GetGamepads(&known)) {
                for (int i = 0; i < known; ++i)
                    if (SDL_Gamepad* pad = SDL_OpenGamepad(ids[i]))
                        m_sdl->pads.insert(ids[i], pad);
                SDL_free(ids);
            }
            // Four times a second while no pad is there (to see one plugged
            // in), sixty while one is.
            m_poll.start(250);
            pollGamepads();
        } else {
            qCWarning(lcApp) << "Gamepads off: SDL said" << SDL_GetError();
        }
    }
#endif
}

void InputRouter::setFocusMode(bool on)
{
    if (m_focusMode == on)
        return;
    m_focusMode = on;
    emit focusModeChanged();
}

void InputRouter::setTvDevice(bool on)
{
    if (m_tvDevice == on)
        return;
    m_tvDevice = on;
    emit tvDeviceChanged();
}

void InputRouter::setContext(const QString& context)
{
    if (m_context == context)
        return;
    m_context = context;
    // A button held across the change does nothing more.
    m_selectHold.stop();
    m_repeat.stop();
    m_held = ButtonCount;
    m_rightRepeat.stop();
    m_rightAction.clear();
    emit contextChanged();
}

QQuickItem* InputRouter::focusRoot() const
{
    return m_focusRoot;
}

void InputRouter::setFocusRoot(QQuickItem* item)
{
    if (m_focusRoot == item)
        return;
    m_focusRoot = item;
    emit focusRootChanged();
}

QString InputRouter::actionFor(const QString& context, Button button)
{
    if (context == QLatin1String("player")) {
        switch (button) {
        case A: return QStringLiteral("playPause");       // and show the bar
        case B: return QStringLiteral("back");            // hide the bar, then leave
        case X: return QStringLiteral("audioSubtitles");
        // The D-pad and the left stick move the ring: along the bar, up to
        // Back and Close, through a panel's rows (Tomer, 2026-12-14; the
        // right stick jumps the time and sets the volume).
        case Left: return QStringLiteral("barLeft");
        case Right: return QStringLiteral("barRight");
        case Up: return QStringLiteral("barUp");
        case Down: return QStringLiteral("barDown");
        case LT: return QStringLiteral("jumpBack");       // 1 min, on while held
        case RT: return QStringLiteral("jumpForward");
        case LB: return QStringLiteral("prevChapter");
        case RB: return QStringLiteral("nextChapter");
        case View: return QStringLiteral("volume");
        case Menu: return QStringLiteral("playerSettings");
        case RightStick: return QStringLiteral("stats");
        default: return {};
        }
    }
    switch (button) {
    case A: return QStringLiteral("select");
    case B: return QStringLiteral("back");
    case Up: return QStringLiteral("up");
    case Down: return QStringLiteral("down");
    case Left: return QStringLiteral("left");
    case Right: return QStringLiteral("right");
    case LB: return QStringLiteral("prevPage");
    case RB: return QStringLiteral("nextPage");
    case LT: return QStringLiteral("pageUp");
    case RT: return QStringLiteral("pageDown");
    case Y: return QStringLiteral("search");
    case Menu: return QStringLiteral("menu");     // Start: continue on the first-run screen
    default: return {};
    }
}

// OK goes on its release, so a hold can be told from a press: a press is
// Return, a hold Menu.
void InputRouter::selectDown()
{
    m_selectHeld = false;
    m_selectHold.start();
}

void InputRouter::selectUp()
{
    if (!m_selectHold.isActive())
        return;   // held: Menu went already
    m_selectHold.stop();
    if (!m_selectHeld)
        sendKey(Qt::Key_Return);
}

bool InputRouter::repeats(Button button)
{
    return button == Up || button == Down || button == Left || button == Right || button == LT || button == RT;
}

void InputRouter::press(Button button, bool down)
{
    if (button < 0 || button >= ButtonCount || m_down[button] == down)
        return;
    m_down[button] = down;
    if (!down && button == A && m_context != QLatin1String("player")) {
        selectUp();
        return;
    }
    if (!down) {
        if (m_held == button) {
            m_repeat.stop();
            m_held = ButtonCount;
        }
        return;
    }
    if (m_context != QLatin1String("player"))
        setFocusMode(true);
    m_lastFromRemote = m_fromRemote;
    if (button == A && m_context != QLatin1String("player")) {
        selectDown();
        return;
    }
    if (repeats(button)) {
        m_held = button;
        m_heldRepeats = 0;
        m_repeat.setInterval(kRepeatDelayMs);
        m_repeat.start();
    }
    fire(button, 0);
}

void InputRouter::fire(Button button, int repeat)
{
    const QString name = actionFor(m_context, button);
    if (name.isEmpty())
        return;
    if (m_context == QLatin1String("player")) {
        // A TV remote's left and right: jumps while the bar is hidden
        // (Main.qml), the ring while it shows.
        if (m_lastFromRemote && (button == Left || button == Right))
            emit action(button == Left ? QStringLiteral("remoteLeft") : QStringLiteral("remoteRight"), repeat);
        else
            emit action(name, repeat);
        return;
    }
    // The pages: the D-pad and A, B are keys, so every control that works
    // with the keyboard works with a gamepad too.
    if (name == QLatin1String("up") || name == QLatin1String("down") || name == QLatin1String("left")
        || name == QLatin1String("right")) {
        if (!m_window)
            return;
        QQuickItem* focused = controlOf(m_window->activeFocusItem());
        if (!focused || !m_focusRoot || !(focused == m_focusRoot.data() || isAncestor(m_focusRoot, focused))) {
            // Nothing of the pages has the focus yet (the mouse was used, or
            // the pages just opened): the first press only shows where it is,
            // unless it lands in a pop-up of the pages.
            if (focused && m_focusRoot && !isAncestor(m_focusRoot, focused))
                arrowKey(arrowOf(name), Qt::NoModifier);
            else
                focusFirst();
            return;
        }
        arrowKey(arrowOf(name), Qt::NoModifier);
    } else if (name == QLatin1String("select")) {
        sendKey(Qt::Key_Return);
    } else if (name == QLatin1String("back")) {
        sendKey(Qt::Key_Escape);
    } else {
        emit action(name, repeat);
    }
}

bool InputRouter::sendKey(int key)
{
    if (!m_window)
        return false;
    QKeyEvent press(QEvent::KeyPress, key, Qt::NoModifier);
    QKeyEvent release(QEvent::KeyRelease, key, Qt::NoModifier);
    m_resending = true;
    QCoreApplication::sendEvent(m_window, &press);
    QCoreApplication::sendEvent(m_window, &release);
    m_resending = false;
    return press.isAccepted();
}

// An arrow key for the pages: the focused control takes it first (a list
// moves along, a field moves its cursor); when it has nowhere to go, the
// focus moves to the nearest control that way.
bool InputRouter::arrowKey(int key, Qt::KeyboardModifiers modifiers)
{
    if (!m_window)
        return false;
    // A closed drop-down keeps its value; the arrows move on, and only OK
    // opens it to pick another (Tomer: on a TV 2026-12-14, on a PC too
    // 2026-12-15).
    {
        QQuickItem* focused = controlOf(m_window->activeFocusItem());
        if (focused && focused->inherits("QQuickComboBox")) {
            const auto* popup = focused->property("popup").value<QObject*>();
            if (!popup || !popup->property("visible").toBool())
                return moveFocus(directionOf(key));
        }
    }
    QKeyEvent press(QEvent::KeyPress, key, modifiers);
    m_resending = true;
    QCoreApplication::sendEvent(m_window, &press);
    m_resending = false;
    if (press.isAccepted()) {
        if (QQuickItem* focused = m_window->activeFocusItem())
            reveal(focused);
        return true;
    }
    return moveFocus(directionOf(key));
}

bool InputRouter::moveFocus(const QString& direction)
{
    if (!m_window)
        return false;
    QQuickItem* current = controlOf(m_window->activeFocusItem());
    // Inside an open pop-up the focus stays in it; else in the pages.
    QQuickItem* scope = m_focusRoot;
    if (current && m_focusRoot && current != m_focusRoot.data() && !isAncestor(m_focusRoot, current)) {
        scope = current;
        while (scope->parentItem() && scope->parentItem() != m_window->contentItem())
            scope = scope->parentItem();
    }
    if (!scope)
        scope = m_window->contentItem();
    if (!current)
        return focusFirst();

    QList<QQuickItem*> candidates;
    collect(scope, candidates);
    const QRectF from = originOf(current);
    QQuickItem* best = nullptr;
    double bestScore = std::numeric_limits<double>::infinity();
    for (QQuickItem* item : std::as_const(candidates)) {
        if (item == current || isAncestor(item, current) || isAncestor(current, item))
            continue;
        const double s = score(from, sceneRect(item), direction);
        if (s < bestScore) {
            bestScore = s;
            best = item;
        }
    }
    // Up out of a page that is scrolled down: the page goes up first,
    // the next Up leaves it.
    if (direction == QLatin1String("up"))
        for (QQuickItem* p = current->parentItem(); p && p != scope; p = p->parentItem()) {
            if (!p->inherits("QQuickFlickable") || p->property("orientation").isValid())
                continue;
            if (best && isAncestor(p, best))
                break;
            const double top = p->property("originY").toDouble();
            if (p->property("contentY").toDouble() > top + 1) {
                p->setProperty("contentY", top);
                return true;
            }
            break;
        }
    // A row that ends (a TV's top tabs, keepsRow): Left and Right stop at
    // its ends instead of leaving for the page (Tomer, 2026-12-15: past the
    // gear the focus went out of sight).
    if ((direction == QLatin1String("left") || direction == QLatin1String("right")) && bestScore >= 1e5)
        for (QQuickItem* p = current->parentItem(); p; p = p->parentItem())
            if (p->property("keepsRow").toBool())
                return true;
    if (!best)
        return false;
    for (QQuickItem* p = best->parentItem(); p && p != scope; p = p->parentItem()) {
        if (isAncestor(p, current))
            break;   // moving inside the group
        if (QQuickItem* entry = entryOf(p, candidates)) {
            best = entry;
            break;
        }
    }
    giveFocus(best);
    reveal(best);
    return true;
}

QVariantList InputRouter::pressables(QQuickItem* root) const
{
    QList<QQuickItem*> items;
    if (root)
        collectPressables(root, items);
    QVariantList out;
    out.reserve(items.size());
    for (QQuickItem* item : std::as_const(items))
        out.append(QVariant::fromValue(static_cast<QObject*>(item)));
    return out;
}

bool InputRouter::focusFirst()
{
    if (!m_window || !m_focusRoot)
        return false;
    // The page's own first control (Pages.focusPage: Home's Resume, a
    // grid's first poster), shown with its ring.
    if (m_focusRoot->metaObject()->indexOfMethod("focusPage()") >= 0) {
        QMetaObject::invokeMethod(m_focusRoot, "focusPage");
        QQuickItem* now = controlOf(m_window->activeFocusItem());
        if (now && isAncestor(m_focusRoot, now) && shown(now)) {
            giveFocus(now);
            reveal(now);
            return true;
        }
    }
    QList<QQuickItem*> candidates;
    collect(m_focusRoot, candidates);
    // The top left one on screen: the page's first control. The side bar
    // comes after the page (the page is where the eye is).
    const QRectF view(QPointF(0, 0), QSizeF(m_window->width(), m_window->height()));
    QQuickItem* side = m_focusRoot->findChild<QQuickItem*>(QStringLiteral("sideBar"));
    QQuickItem* best = nullptr;
    double bestScore = std::numeric_limits<double>::infinity();
    for (QQuickItem* item : std::as_const(candidates)) {
        const QRectF r = sceneRect(item);
        if (!view.intersects(r))
            continue;
        const double s = r.top() * 4 + r.left() + (side && isAncestor(side, item) ? 1e6 : 0);
        if (s < bestScore) {
            bestScore = s;
            best = item;
        }
    }
    if (!best)
        return false;
    giveFocus(best);
    reveal(best);
    return true;
}

bool InputRouter::pageMove(int step)
{
    if (!m_window || !m_focusRoot)
        return false;
    QQuickItem* current = controlOf(m_window->activeFocusItem());
    if (!current || !isAncestor(m_focusRoot, current))
        return focusFirst();
    // The page that scrolls up and down: the nearest such parent.
    QQuickItem* flick = nullptr;
    for (QQuickItem* p = current->parentItem(); p && p != m_focusRoot.data(); p = p->parentItem()) {
        if (p->inherits("QQuickFlickable") && p->property("contentHeight").toDouble() > p->height() + 1
            && p->property("flickableDirection").toInt() != 1 /* HorizontalFlick */) {
            flick = p;
            break;
        }
    }
    const QPointF spot = originOf(current).center();
    if (!flick) {
        // Nothing scrolls: a few steps that way.
        bool moved = false;
        for (int i = 0; i < 4; ++i)
            moved = moveFocus(step > 0 ? QStringLiteral("down") : QStringLiteral("up")) || moved;
        return moved;
    }
    const double top = flick->property("originY").toDouble();
    const double maxY = top + std::max(0.0, flick->property("contentHeight").toDouble() - flick->height());
    const double y = flick->property("contentY").toDouble();
    const double want = std::clamp(y + step * flick->height() * 0.85, top, maxY);
    flick->setProperty("contentY", want);
    // The control under the same spot now, or nearest it, inside the page.
    const QRectF view = sceneRect(flick);
    QList<QQuickItem*> candidates;
    collect(flick, candidates);
    QQuickItem* best = nullptr;
    double bestDistance = std::numeric_limits<double>::infinity();
    for (QQuickItem* item : std::as_const(candidates)) {
        const QRectF r = sceneRect(item);
        if (!view.intersects(r))
            continue;
        const QPointF d = r.center() - spot;
        const double distance = std::abs(d.y()) * 2 + std::abs(d.x());
        if (distance < bestDistance) {
            bestDistance = distance;
            best = item;
        }
    }
    if (best && best != current) {
        giveFocus(best);
        reveal(best);
    }
    return want != y;
}

// Scrolls every list or page the item is in so it shows whole.
void InputRouter::reveal(QQuickItem* item)
{
    if (!item)
        return;
    QQuickItem* target = item;
    if (auto* current = item->property("currentItem").value<QQuickItem*>())
        target = current;
    // A control in a Settings row: the whole row card shows, not only its
    // switch (Tomer, 2026-12-15: the Languages row stayed cut off).
    for (QQuickItem* p = target; p; p = p->parentItem())
        if (p->property("revealWhole").toBool()) {
            target = p;
            break;
        }
    for (QQuickItem* p = target->parentItem(); p; p = p->parentItem()) {
        if (!p->inherits("QQuickFlickable"))
            continue;
        auto* content = p->property("contentItem").value<QQuickItem*>();
        if (!content)
            continue;
        const QRectF r = target->mapRectToItem(content, QRectF(0, 0, target->width(), target->height()));
        // A TV: some of the next row shows too, so the walk can be seen.
        const double margin = m_tvDevice ? std::max(12.0, p->height() * 0.12) : 12;
        const bool vertical = p->property("contentHeight").toDouble() > p->height() + 1;
        const bool horizontal = p->property("contentWidth").toDouble() > p->width() + 1;
        if (vertical && !p->property("orientation").isValid()) {
            const double y = p->property("contentY").toDouble();
            const double top = p->property("originY").toDouble();
            const double maxY = top + p->property("contentHeight").toDouble() - p->height();
            double want = y;
            // The page's first control (Home's Resume under the hero, the
            // first Settings row under the subtitle sample): all the way
            // up, so what is above it shows too (Tomer, 2026-12-15: the hero
            // stayed cut off and Up did not bring it back).
            // Not in a list or a grid (Discover's posters): there the
            // focus walks its own entries and the view follows it (Tomer,
            // 2026-12-15: below the third row the grid jumped to its top).
            const bool list = p->property("currentIndex").isValid();
            bool first = !list;
            if (first) {
                QList<QQuickItem*> controls;
                collect(p, controls);
                const double from = sceneRect(target).top() - 1;
                for (QQuickItem* other : std::as_const(controls))
                    if (other != target && !isAncestor(other, target) && !isAncestor(target, other)
                        && sceneRect(other).top() < from) {
                        first = false;
                        break;
                    }
            }
            if (first || (!list && r.top() - top < p->height() * 0.4))
                want = top;
            else if (r.top() < y)
                want = r.top() - margin;
            else if (r.bottom() > y + p->height())
                want = r.bottom() - p->height() + margin;
            want = std::clamp(want, top, std::max(top, maxY));
            if (want != y)
                p->setProperty("contentY", want);
        }
        Q_UNUSED(horizontal);
    }
}

bool InputRouter::eventFilter(QObject* watched, QEvent* event)
{
    if (!m_watched || watched != m_watched || m_resending)
        return QObject::eventFilter(watched, event);
    // A TV remote in the player works like a gamepad's D-pad and A (Tomer,
    // 2026-12-13): left and right walk the bar's buttons, up and down are
    // the volume, OK presses. The router repeats a held key itself.
    if ((event->type() == QEvent::KeyPress || event->type() == QEvent::KeyRelease) && m_tvDevice
        && m_context == QLatin1String("player")) {
        auto* key = static_cast<QKeyEvent*>(event);
        Button button = ButtonCount;
        switch (key->key()) {
        case Qt::Key_Up: button = Up; break;
        case Qt::Key_Down: button = Down; break;
        case Qt::Key_Left: button = Left; break;
        case Qt::Key_Right: button = Right; break;
        case Qt::Key_Select: case Qt::Key_Enter: case Qt::Key_Return: button = A; break;
        default: break;
        }
        if (button != ButtonCount && !(key->modifiers() & ~Qt::KeypadModifier)) {
            if (!key->isAutoRepeat()) {
                m_fromRemote = true;
                press(button, event->type() == QEvent::KeyPress);
                m_fromRemote = false;
            }
            return true;
        }
    }
    switch (event->type()) {
    case QEvent::KeyPress: {
        auto* key = static_cast<QKeyEvent*>(event);
        switch (key->key()) {
        case Qt::Key_Up: case Qt::Key_Down: case Qt::Key_Left: case Qt::Key_Right:
            if (m_context == QLatin1String("player"))
                break;
            setFocusMode(true);
            if (key->modifiers() & ~Qt::KeypadModifier)
                break;   // Shift+arrows select text, Alt+Left is Back
            {
                QQuickItem* item = m_window->activeFocusItem();
                QQuickItem* focused = controlOf(item);
                const bool inPages = item && m_focusRoot
                                     && (item == m_focusRoot.data() || isAncestor(m_focusRoot, item));
                if (!item || (inPages && (!focused || !isAncestor(m_focusRoot, focused)))) {
                    focusFirst();
                    return true;
                }
            }
            arrowKey(key->key(), key->modifiers());
            return true;
        case Qt::Key_Tab: case Qt::Key_Backtab:
            setFocusMode(true);
            break;
        case Qt::Key_Select: case Qt::Key_Enter:
            // A TV remote's middle button: Enter, as on the keyboard.
            setFocusMode(true);
            if (key->key() == Qt::Key_Select) {
                if (!key->isAutoRepeat())
                    selectDown();
                return true;
            }
            break;
        default:
            break;
        }
        break;
    }
    case QEvent::KeyRelease:
        if (static_cast<QKeyEvent*>(event)->key() == Qt::Key_Select && !static_cast<QKeyEvent*>(event)->isAutoRepeat()) {
            selectUp();
            return true;
        }
        break;
    case QEvent::MouseMove: {
        const QPointF pos = static_cast<QMouseEvent*>(event)->scenePosition();
        // A window opening, or a page moving under a still pointer, sends
        // moves too; only a real move of a few pixels ends focus mode.
        if (m_lastMouse.x() >= 0 && (pos - m_lastMouse).manhattanLength() > 4)
            setFocusMode(false);
        m_lastMouse = pos;
        break;
    }
    case QEvent::MouseButtonPress:
    case QEvent::Wheel:
    case QEvent::TouchBegin:
        setFocusMode(false);
        break;
    default:
        break;
    }
    return QObject::eventFilter(watched, event);
}

void InputRouter::axis(Axis which, double value)
{
    if (which < 0 || which >= AxisCount)
        return;
    m_axes[which] = value;
    auto stick = [this](double v, Button low, Button high) {
        const bool lowOn = m_down[low], highOn = m_down[high];
        if (v <= -kStickOn && !lowOn) {
            press(high, false);
            press(low, true);
        } else if (v >= kStickOn && !highOn) {
            press(low, false);
            press(high, true);
        } else if (std::abs(v) < kStickOff) {
            if (lowOn) press(low, false);
            if (highOn) press(high, false);
        }
    };
    switch (which) {
    case LeftX:
        // The bigger push wins, so a diagonal moves one way. The left stick
        // is the D-pad, in the pages and in the player alike.
        if (std::abs(value) >= std::abs(m_axes[LeftY]) || std::abs(value) < kStickOff)
            stick(value, Left, Right);
        break;
    case LeftY:
        if (std::abs(value) >= std::abs(m_axes[LeftX]) || std::abs(value) < kStickOff)
            stick(value, Up, Down);
        break;
    case RightX:
    case RightY:
        rightStick();
        break;
    case TriggerLeft:
        if (value >= kTriggerOn) press(LT, true);
        else if (value < kTriggerOff) press(LT, false);
        break;
    case TriggerRight:
        if (value >= kTriggerOn) press(RT, true);
        else if (value < kTriggerOff) press(RT, false);
        break;
    default:
        break;
    }
}

// The player's right stick: sideways jumps 10 s (on every 300 ms while
// held, longer after a while: Main.qml), up and down the volume (a step
// every 150 ms). The bigger push wins; let go under the lower line.
void InputRouter::rightStick()
{
    const double x = m_axes[RightX], y = m_axes[RightY];
    const double push = std::max(std::abs(x), std::abs(y));
    QString want;
    if (m_context == QLatin1String("player") && push >= (m_rightAction.isEmpty() ? kStickOn : kStickOff)) {
        if (std::abs(x) >= std::abs(y))
            want = x < 0 ? QStringLiteral("seekBack") : QStringLiteral("seekForward");
        else
            want = y < 0 ? QStringLiteral("volumeUp") : QStringLiteral("volumeDown");
    }
    if (want == m_rightAction)
        return;
    m_rightAction = want;
    m_rightRepeats = 0;
    m_rightRepeat.stop();
    if (want.isEmpty())
        return;
    emit action(want, 0);
    m_rightRepeat.start(want.startsWith(QLatin1String("seek")) ? 300 : 150);
}

void InputRouter::setGamepads(int count, const QString& name)
{
    if (count == m_gamepads && name == m_gamepadName)
        return;
    const bool arrived = count > m_gamepads;
    m_gamepads = count;
    m_gamepadName = name;
    emit gamepadsChanged();
    if (arrived)
        qCInfo(lcApp) << "Gamepad connected:" << name;
}

void InputRouter::pollGamepads()
{
#ifdef CJ_HAVE_SDL3
    if (!m_sdl)
        return;
    // Only the app in front reads the pads: a game in another window must
    // not pause the video here.
    const bool front = QGuiApplication::applicationState() == Qt::ApplicationActive;
    SDL_Event e;
    while (SDL_PollEvent(&e)) {
        switch (e.type) {
        case SDL_EVENT_GAMEPAD_ADDED:
            if (SDL_Gamepad* pad = SDL_OpenGamepad(e.gdevice.which))
                m_sdl->pads.insert(e.gdevice.which, pad);
            break;
        case SDL_EVENT_GAMEPAD_REMOVED:
            if (SDL_Gamepad* pad = m_sdl->pads.take(e.gdevice.which))
                SDL_CloseGamepad(pad);
            break;
        case SDL_EVENT_GAMEPAD_BUTTON_DOWN:
        case SDL_EVENT_GAMEPAD_BUTTON_UP: {
            Button b;
            if (buttonOf(e.gbutton.button, b))
                press(b, front && e.type == SDL_EVENT_GAMEPAD_BUTTON_DOWN);
            break;
        }
        case SDL_EVENT_GAMEPAD_AXIS_MOTION: {
            const double v = front ? e.gaxis.value / 32767.0 : 0;
            switch (e.gaxis.axis) {
            case SDL_GAMEPAD_AXIS_LEFTX: axis(LeftX, v); break;
            case SDL_GAMEPAD_AXIS_LEFTY: axis(LeftY, v); break;
            case SDL_GAMEPAD_AXIS_RIGHTX: axis(RightX, v); break;
            case SDL_GAMEPAD_AXIS_RIGHTY: axis(RightY, v); break;
            case SDL_GAMEPAD_AXIS_LEFT_TRIGGER: axis(TriggerLeft, v); break;
            case SDL_GAMEPAD_AXIS_RIGHT_TRIGGER: axis(TriggerRight, v); break;
            default: break;
            }
            break;
        }
        default:
            break;
        }
    }
    const int count = int(m_sdl->pads.size());
    QString name;
    if (count > 0)
        name = QString::fromUtf8(SDL_GetGamepadName(*m_sdl->pads.cbegin()));
    setGamepads(count, name);
    const int every = count > 0 ? 16 : 250;
    if (m_poll.interval() != every)
        m_poll.setInterval(every);
#endif
}

} // namespace cj
