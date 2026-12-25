#pragma once
#include "PlaybackSession.h"
#include <QPointer>
#include <QQuickItem>

namespace cj {

class MpvPlayer;

// The video surface the UI places in its window (QML name: VideoSurface).
// It shows the video of the PlaybackSession's target when that target is this
// computer's mpv, and nothing otherwise (e.g. while casting). mpv draws through
// its OpenGL render API straight into the window's picture, under the items
// above this one (a QSGRenderNode). Until 0.4.5 it drew into a framebuffer of
// its own, which Qt Quick then drew again over the whole window.
//
// mpv fills the whole window, so the surface has to as well: at 0, 0, the
// window's size. Where it cannot, the phone, the video has a layer of its own
// (AndroidVideo) and this draws nothing.
//
// Needs Qt Quick to run on OpenGL: call useOpenGL() before the first window.
class MpvVideoItem : public QQuickItem
{
    Q_OBJECT
    Q_PROPERTY(cj::PlaybackSession* playbackSession READ session WRITE setSession NOTIFY sessionChanged)
    Q_PROPERTY(bool covered READ covered WRITE setCovered NOTIFY coveredChanged)

public:
    explicit MpvVideoItem(QQuickItem* parent = nullptr);

    PlaybackSession* session() const { return m_session; }
    void setSession(PlaybackSession* session);
    bool covered() const { return m_covered; }
    void setCovered(bool covered);
    MpvPlayer* target() const;

    // Selects OpenGL for Qt Quick (and a core profile on macOS). Call after
    // QGuiApplication exists and before any QML window is created.
    static void useOpenGL();

signals:
    void sessionChanged();
    void coveredChanged();

protected:
    QSGNode* updatePaintNode(QSGNode* node, UpdatePaintNodeData*) override;

private:
    QPointer<PlaybackSession> m_session;
    QMetaObject::Connection m_loadRequested;
    QMetaObject::Connection m_stateChanged;
    bool m_covered = false;
};

} // namespace cj
