#pragma once
#include <QObject>
#include <QPointer>

class QQuickWindow;
class QWindow;

namespace cj {

class MpvPlayer;

// Windows only. Takes away the 1 px border Windows 11 draws round a framed
// window, so nothing but the picture or the app reaches the screen's edges in
// full screen (Tomer, 2026-12-07: no border, ever; OLED screens).
void removeWindowBorder(QWindow* window);

// Windows only. A borderless OpenGL window that exactly fills a screen is
// taken out of the desktop's composition by the graphics driver (on Intel,
// 2026-12-13): a see-through app window then goes black over mpv's video
// window, which comes and goes, and Qt's own video flashes and stalls. Qt's
// answer is a 1 px border, which Tomer ruled out. Instead the window grows
// one pixel row past a screen edge no other screen touches, where nothing
// is drawn, whenever it would fill a screen exactly.
void keepOutOfExclusiveFullScreen(QWindow* window);

// Windows only (docs/NATIVE_VIDEO.md). A plain window that mpv draws the
// video in, kept straight under the app window, which is see-through where
// the video shows. Qt never composes the video, which roughly halves the
// graphics load against the VideoSurface path (docs/PERFORMANCE.md).
//
// The app window becomes the video window's owned window, so Windows keeps
// it above the video; it keeps the taskbar button. Keys and the mouse stay
// with the app window.
//
// Call prepareGraphics() before the first window is made, then create this
// for the app window before the first video loads.
class NativeVideoWindow : public QObject
{
    Q_OBJECT

public:
    // An alpha channel for the app window, and OpenGL for Qt Quick.
    static void prepareGraphics();

    NativeVideoWindow(QQuickWindow* app, MpvPlayer* player);
    ~NativeVideoWindow() override;

private:
    void follow();
    void release();

    QPointer<QQuickWindow> m_app;
    QPointer<MpvPlayer> m_player;
    QWindow* m_video = nullptr;
    int m_reportedHeight = 0;
};

} // namespace cj
