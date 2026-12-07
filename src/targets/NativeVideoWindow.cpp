#include "NativeVideoWindow.h"

#include "Logging.h"
#include "MpvPlayer.h"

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

namespace cj {

namespace {

HWND hwndOf(QWindow* window) { return reinterpret_cast<HWND>(window->winId()); }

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

} // namespace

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

    const HWND video = hwndOf(m_video);
    const HWND appHwnd = hwndOf(app);
    // No taskbar button, never activated; the app window keeps both.
    SetWindowLongPtrW(video, GWL_EXSTYLE,
                      (GetWindowLongPtrW(video, GWL_EXSTYLE) | WS_EX_TOOLWINDOW | WS_EX_NOACTIVATE)
                          & ~static_cast<LONG_PTR>(WS_EX_LAYERED));
    SetWindowLongPtrW(appHwnd, GWLP_HWNDPARENT, reinterpret_cast<LONG_PTR>(video));
    SetWindowLongPtrW(appHwnd, GWL_EXSTYLE, GetWindowLongPtrW(appHwnd, GWL_EXSTYLE) | WS_EX_APPWINDOW);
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

// Same place and size as the app window, straight under it, hidden while
// the app window is minimized or hidden.
void NativeVideoWindow::follow()
{
    if (!m_app || !m_video)
        return;
    const bool shown = m_app->isVisible() && m_app->visibility() != QWindow::Minimized;
    if (shown && m_video->geometry() != m_app->geometry())
        m_video->setGeometry(m_app->geometry());
    if (m_video->isVisible() != shown)
        m_video->setVisible(shown);
    if (!shown)
        return;
    SetWindowPos(hwndOf(m_video), hwndOf(m_app), 0, 0, 0, 0, SWP_NOMOVE | SWP_NOSIZE | SWP_NOACTIVATE);
    // The upscalers size themselves to the picture's height on screen.
    const int height = qRound(m_app->height() * m_app->devicePixelRatio());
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
