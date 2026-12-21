#include "NativeVideoWindow.h"

#include "Logging.h"
#include "MpvPlayer.h"

#include <QAbstractNativeEventFilter>
#include <QCoreApplication>
#include <QEvent>
#include <QGuiApplication>
#include <QQuickWindow>
#include <QSurfaceFormat>
#include <QTimer>
#include <QWindow>

#ifndef NOMINMAX
#  define NOMINMAX
#endif
#include <windows.h>
#include <dwmapi.h>
#include <shobjidl.h>

namespace cj {

namespace {

HWND hwndOf(QWindow* window) { return reinterpret_cast<HWND>(window->winId()); }

// The app window is owned by the video window (so it always stays on top
// of it), and an owned window gets a taskbar button only through
// WS_EX_APPWINDOW, which the taskbar reads when a window is shown, not when
// its style changes. Tomer saw the button vanish (2026-12-13). Ask the
// taskbar for it outright, each time the video window comes up.
void keepTaskbarButton(HWND app)
{
    ITaskbarList* taskbar = nullptr;
    if (FAILED(CoCreateInstance(CLSID_TaskbarList, nullptr, CLSCTX_INPROC_SERVER, IID_ITaskbarList,
                                reinterpret_cast<void**>(&taskbar)))
        || !taskbar)
        return;
    if (SUCCEEDED(taskbar->HrInit()))
        taskbar->AddTab(app);
    taskbar->Release();
}

// A close sent to the video window (a script's CloseMainWindow can reach it;
// Alt+F4 cannot) closes the app window instead. Once the app window is gone
// it lets the close through: Qt's quit closes every window first and gives
// up if one refuses.
class CloseForwarder : public QObject
{
public:
    CloseForwarder(QWindow* app, QObject* parent) : QObject(parent), m_app(app) {}

    bool eventFilter(QObject*, QEvent* event) override
    {
        if (event->type() != QEvent::Close || !m_app || !m_app->isVisible())
            return false;
        event->ignore();
        QMetaObject::invokeMethod(m_app.data(), &QWindow::close, Qt::QueuedConnection);
        return true;
    }

private:
    QPointer<QWindow> m_app;
};

// The screen a window rectangle fills exactly, if it fills one.
bool fillsAScreen(const RECT& rect, RECT* screen)
{
    MONITORINFO info {};
    info.cbSize = sizeof info;
    if (!GetMonitorInfoW(MonitorFromRect(&rect, MONITOR_DEFAULTTONEAREST), &info))
        return false;
    *screen = info.rcMonitor;
    return EqualRect(&rect, &info.rcMonitor);
}

// A window that exactly fills a screen grows by one pixel row (or column)
// past an edge that no other screen touches; that row is drawn nowhere.
RECT pastAFreeEdge(const RECT& screen)
{
    const RECT grown[] = {
        { screen.left, screen.top, screen.right, screen.bottom + 1 },
        { screen.left, screen.top - 1, screen.right, screen.bottom },
        { screen.left, screen.top, screen.right + 1, screen.bottom },
        { screen.left - 1, screen.top, screen.right, screen.bottom },
    };
    for (const RECT& rect : grown) {
        RECT strip {};
        SubtractRect(&strip, &rect, &screen);
        if (!MonitorFromRect(&strip, MONITOR_DEFAULTTONULL))
            return rect;
    }
    return grown[0];  // screens on all four sides: the row shows on one
}

// See keepOutOfExclusiveFullScreen.
class FullScreenGrower : public QAbstractNativeEventFilter
{
public:
    explicit FullScreenGrower(HWND window) : m_window(window) {}

    bool nativeEventFilter(const QByteArray&, void* message, qintptr*) override
    {
        auto* msg = static_cast<MSG*>(message);
        if (msg->hwnd != m_window || msg->message != WM_WINDOWPOSCHANGING)
            return false;
        auto* pos = reinterpret_cast<WINDOWPOS*>(msg->lParam);
        if ((pos->flags & SWP_NOMOVE) && (pos->flags & SWP_NOSIZE))
            return false;
        RECT now {};
        GetWindowRect(m_window, &now);
        RECT next = now;
        if (!(pos->flags & SWP_NOMOVE))
            OffsetRect(&next, pos->x - now.left, pos->y - now.top);
        if (!(pos->flags & SWP_NOSIZE)) {
            next.right = next.left + pos->cx;
            next.bottom = next.top + pos->cy;
        }
        RECT screen {};
        if (!fillsAScreen(next, &screen))
            return false;
        const RECT grown = pastAFreeEdge(screen);
        pos->x = grown.left;
        pos->y = grown.top;
        pos->cx = grown.right - grown.left;
        pos->cy = grown.bottom - grown.top;
        pos->flags &= ~static_cast<UINT>(SWP_NOMOVE | SWP_NOSIZE);
        return false;  // Qt goes on with the grown rectangle
    }

private:
    HWND m_window;
};

} // namespace

void keepOutOfExclusiveFullScreen(QWindow* window)
{
    auto* grower = new FullScreenGrower(hwndOf(window));
    QCoreApplication::instance()->installNativeEventFilter(grower);
    QObject::connect(window, &QObject::destroyed, qApp, [grower] {
        QCoreApplication::instance()->removeNativeEventFilter(grower);
        delete grower;
    });
}

void removeWindowBorder(QWindow* window)
{
    // DWMWA_BORDER_COLOR and DWMWA_COLOR_NONE, spelled out: older SDK and
    // MinGW headers lack them. Windows 10 ignores the call (it draws none).
    constexpr DWORD kBorderColor = 34;
    constexpr COLORREF kColorNone = 0xFFFFFFFE;
    DwmSetWindowAttribute(hwndOf(window), kBorderColor, &kColorNone, sizeof kColorNone);
}

void NativeVideoWindow::prepareGraphics()
{
    QSurfaceFormat format = QSurfaceFormat::defaultFormat();
    format.setAlphaBufferSize(8);
    QSurfaceFormat::setDefaultFormat(format);
    // Qt Quick's own Direct3D 11 output drew an opaque block over the video
    // in a see-through window (2026-12-07); OpenGL composes correctly.
    QQuickWindow::setGraphicsApi(QSGRendererInterface::OpenGL);
}

NativeVideoWindow::NativeVideoWindow(QQuickWindow* app, MpvPlayer* player)
    : QObject(app)
    , m_app(app)
    , m_player(player)
{
    m_video = new QWindow;
    m_video->setFlags(Qt::Window | Qt::FramelessWindowHint | Qt::WindowDoesNotAcceptFocus);
    m_video->setTitle(app->title());
    m_video->setGeometry(app->geometry());
    // No alpha channel: the default format has one (for the app window), and
    // Qt makes such windows layered, which Windows never shows unless told.
    QSurfaceFormat opaque = m_video->format();
    opaque.setAlphaBufferSize(0);
    m_video->setFormat(opaque);
    m_video->create();
    removeWindowBorder(m_video);

    const HWND video = hwndOf(m_video);
    const HWND appHwnd = hwndOf(app);
    // No taskbar button, never activated; the app window keeps both.
    SetWindowLongPtrW(video, GWL_EXSTYLE,
                      (GetWindowLongPtrW(video, GWL_EXSTYLE) | WS_EX_TOOLWINDOW | WS_EX_NOACTIVATE)
                          & ~static_cast<LONG_PTR>(WS_EX_LAYERED));
    SetWindowLongPtrW(appHwnd, GWLP_HWNDPARENT, reinterpret_cast<LONG_PTR>(video));
    SetWindowLongPtrW(appHwnd, GWL_EXSTYLE, GetWindowLongPtrW(appHwnd, GWL_EXSTYLE) | WS_EX_APPWINDOW);
    keepTaskbarButton(appHwnd);
    player->setNativeWindow(static_cast<int64_t>(m_video->winId()));

    connect(app, &QWindow::xChanged, this, &NativeVideoWindow::follow);
    connect(app, &QWindow::yChanged, this, &NativeVideoWindow::follow);
    connect(app, &QWindow::widthChanged, this, &NativeVideoWindow::follow);
    connect(app, &QWindow::heightChanged, this, &NativeVideoWindow::follow);
    connect(app, &QWindow::visibilityChanged, this, &NativeVideoWindow::follow);
    connect(app, &QWindow::activeChanged, this, &NativeVideoWindow::follow);
    // Another program raised over the app and then closed: the app window
    // comes back up without an activation Qt reports. A cheap re-check.
    auto* keepUnder = new QTimer(this);
    connect(keepUnder, &QTimer::timeout, this, &NativeVideoWindow::follow);
    keepUnder->start(500);

    // Qt quits when its last visible window closes, and the video window
    // would keep it open: closing the app window ends the app.
    connect(app, &QWindow::visibleChanged, this, [this](bool visible) {
        if (visible)
            return;
        // Now, not on aboutToQuit: Qt's quit closes (and so destroys) every
        // window first, the video window included, under mpv's output.
        release();
        QMetaObject::invokeMethod(qApp, &QCoreApplication::quit, Qt::QueuedConnection);
    });
    m_video->installEventFilter(new CloseForwarder(app, m_video));
    connect(qApp, &QCoreApplication::aboutToQuit, this, &NativeVideoWindow::release);

    follow();
    qCInfo(lcTargets) << "Native video window ready at" << m_video->geometry();
}

NativeVideoWindow::~NativeVideoWindow()
{
    release();
    delete m_video;
}

// Exactly over the app window's drawing area, straight under it, hidden
// while the app window is minimized or hidden. Placed in physical pixels:
// Qt's logical geometry at 175 % rounds, and left the video 2 px off the
// screen's top-left corner in full screen (2026-12-07).
void NativeVideoWindow::follow()
{
    if (!m_app || !m_video)
        return;
    const bool shown = m_app->isVisible() && m_app->visibility() != QWindow::Minimized;
    if (m_video->isVisible() != shown) {
        m_video->setVisible(shown);
        if (shown)
            keepTaskbarButton(hwndOf(m_app));
    }
    if (!shown)
        return;
    const HWND appHwnd = hwndOf(m_app);
    const HWND video = hwndOf(m_video);
    RECT area {};
    GetClientRect(appHwnd, &area);
    POINT origin { 0, 0 };
    ClientToScreen(appHwnd, &origin);
    OffsetRect(&area, origin.x, origin.y);
    // In full screen the app window reaches one row past the screen
    // (keepOutOfExclusiveFullScreen); the video fills the screen exactly.
    MONITORINFO screen {};
    screen.cbSize = sizeof screen;
    if (GetMonitorInfoW(MonitorFromWindow(appHwnd, MONITOR_DEFAULTTONEAREST), &screen))
        IntersectRect(&area, &area, &screen.rcMonitor);
    RECT now {};
    GetWindowRect(video, &now);
    UINT flags = SWP_NOACTIVATE;
    if (EqualRect(&now, &area))
        flags |= SWP_NOMOVE | SWP_NOSIZE;
    SetWindowPos(video, appHwnd, area.left, area.top, area.right - area.left, area.bottom - area.top, flags);
    // The upscalers size themselves to the picture's height on screen.
    const int height = area.bottom - area.top;
    if (height != m_reportedHeight && m_player) {
        m_reportedHeight = height;
        m_player->updateViewportHeight(height, 0);
    }
}

// mpv's output must close before mpv is destroyed (see
// MpvPlayer::releaseNativeWindow), and the app window must stop being owned
// by the video window before that goes, or Windows destroys it behind Qt's
// back. Runs once.
void NativeVideoWindow::release()
{
    if (!m_video || !m_video->handle())
        return;
    if (m_player)
        m_player->releaseNativeWindow();
    if (m_app && m_app->handle())
        SetWindowLongPtrW(hwndOf(m_app), GWLP_HWNDPARENT, 0);
    m_video->hide();
    m_video->destroy();
}

} // namespace cj
