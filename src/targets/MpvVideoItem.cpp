#include "MpvVideoItem.h"

#include "Assign.h"
#include "Logging.h"
#include "MpvPlayer.h"
#include "PlaybackSession.h"

#include <QElapsedTimer>
#include <QOpenGLContext>
#include <QOpenGLFunctions>
#include <QQuickOpenGLUtils>
#include <QQuickWindow>
#include <QSGRenderNode>
#include <QScopeGuard>
#include <QSurfaceFormat>
#include <mpv/render_gl.h>

#include <algorithm>
#include <memory>
#include <utility>

#ifdef Q_OS_MACOS
#include "MetalFxUpscaler.h"
#endif

namespace cj {
namespace {

void* getProcAddress(void*, const char* name)
{
    QOpenGLContext* ctx = QOpenGLContext::currentContext();
    return ctx ? reinterpret_cast<void*>(ctx->getProcAddress(QByteArray(name))) : nullptr;
}

// Lives on Qt Quick's render thread, where the OpenGL context is current.
class MpvRenderer : public QSGRenderNode
{
public:
    ~MpvRenderer() override
    {
        QObject::disconnect(m_swapConnection);
        releaseContext();
    }

    // Runs on the render thread while the GUI thread is blocked, so reading the
    // item is safe here. Only keep the render context while media is active.
    void synchronize(MpvVideoItem* video)
    {
        m_rect = {QPointF(), video->size()};
        MpvPlayer* t = video->target();
        const auto* session = video->session();
        // With mpv in its own window (NativeVideoWindow) there is nothing to draw here.
        const bool hasVideoOutput = t && !t->usesNativeWindow() && session
                                    && (session->hasMedia() || session->loading());
        if (!m_ctx && hasVideoOutput)
            createContext(video, t);
        m_hasVideoOutput = hasVideoOutput;
        m_pendingLoadId = t ? t->pendingRenderLoad() : 0;
        m_covered = video->covered();
        m_target = t;
        m_metalFx = t && t->upscaler() == Upscaler::MetalFx;
        m_upscaleHeight = t ? t->upscaleHeight() : 0;
        m_videoSize = t ? QSize(t->videoWidth(), t->videoHeight()) : QSize();

        auto* window = video->window();
        m_pixels = window ? window->size() * window->effectiveDevicePixelRatio() : QSize();
        if (window && !m_swapConnection) {
            m_swapConnection = QObject::connect(window, &QQuickWindow::frameSwapped, window,
                                                [this] { onFrameSwapped(); }, Qt::DirectConnection);
        }
        const bool playing = t && window && window->isExposed() && !m_covered && session
            && session->state() == PlaybackState::Playing && !session->buffering();
        const double fps = playing ? t->videoFps() * session->speed() : 0;
        // Leave room for the ordinary cadence of video and display refresh
        // rates that don't divide evenly.
        const double threshold = fps > 0 ? qMax(48.0, 1900.0 / fps) : 0;
        const uint64_t epoch = t ? t->presentationEpoch() : 0;
        if (epoch != m_presentationEpoch || (threshold > 0) != (m_gapThreshold > 0)) {
            m_lastSwap.invalidate();
            m_videoFramePending = false;
        }
        m_presentationEpoch = epoch;
        m_gapThreshold = threshold;
    }

    void releaseResources() override { releaseContext(); }
    RenderingFlags flags() const override { return BoundedRectRendering | OpaqueRendering; }
    QRectF rect() const override { return m_rect; }
    StateFlags changedStates() const override
    {
        return DepthState | StencilState | ScissorState | ColorState | BlendState | CullState | ViewportState
            | RenderTargetState;
    }

    void render(const RenderState*) override
    {
        if (!m_hasVideoOutput) {
            if (m_ctx) {
                releaseContext();
                QQuickOpenGLUtils::resetOpenGLState();
                qCInfo(lcTargets) << "mpv render context released";
            }
            return;
        }
        if (!m_ctx)
            return;
        // The window's, or a texture when the window is being grabbed.
        GLint target = 0;
        QOpenGLContext::currentContext()->functions()->glGetIntegerv(GL_FRAMEBUFFER_BINDING, &target);
        if (m_target && (m_pixels.height() != m_reportedHeight
                         || (m_pendingLoadId != 0 && m_pendingLoadId != m_reportedLoadId))) {
            m_reportedHeight = m_pixels.height();
            m_reportedLoadId = m_pendingLoadId;
            auto* player = m_target.data();
            QMetaObject::invokeMethod(player, [player, height = m_reportedHeight, loadId = m_reportedLoadId] {
                player->updateViewportHeight(height, loadId);
            }, Qt::QueuedConnection);
        }
        if (m_covered) {
            // Keep mpv's playback clock running while an opaque menu covers
            // the picture. Qt can draw the menu without waiting for a
            // presentation time we won't use.
            int skip = 1;
            int waitForTarget = 0;
            mpv_render_param params[] = {
                {MPV_RENDER_PARAM_SKIP_RENDERING, &skip},
                {MPV_RENDER_PARAM_BLOCK_FOR_TARGET_TIME, &waitForTarget},
                {MPV_RENDER_PARAM_INVALID, nullptr},
            };
            mpv_render_context_render(m_ctx, params);
            return;
        }
        if (m_gapThreshold > 0) {
            mpv_render_frame_info frame{};
            mpv_render_context_get_info(m_ctx, {MPV_RENDER_PARAM_NEXT_FRAME_INFO, &frame});
            // Resizing the window or painting controls can reuse the old frame.
            if ((frame.flags & MPV_RENDER_FRAME_INFO_PRESENT)
                && !(frame.flags & (MPV_RENDER_FRAME_INFO_REDRAW | MPV_RENDER_FRAME_INFO_REPEAT)))
                m_videoFramePending = true;
        }
        // Qt goes on where it was.
        const auto restore = qScopeGuard([target] {
            QOpenGLContext::currentContext()->functions()->glBindFramebuffer(GL_FRAMEBUFFER, GLuint(target));
        });
#ifdef Q_OS_MACOS
        if (m_metalFx && renderWithMetalFx(target))
            return;
        if (!m_metalFx)
            m_upscaler.reset();  // off: give back its textures
#endif
        draw(target, m_pixels, true);
    }

private:
    // mpv expects default GL state, and Qt Quick expects its own back.
    // bottomUp: the window's own picture has its first line at the bottom.
    void draw(int framebuffer, QSize size, bool bottomUp)
    {
        mpv_opengl_fbo fbo{framebuffer, size.width(), size.height(), 0};
        int flipY = bottomUp;
        mpv_render_param params[] = {
            {MPV_RENDER_PARAM_OPENGL_FBO, &fbo},
            {MPV_RENDER_PARAM_FLIP_Y, &flipY},
            {MPV_RENDER_PARAM_INVALID, nullptr},
        };
        QQuickOpenGLUtils::resetOpenGLState();
        mpv_render_context_render(m_ctx, params);
        QQuickOpenGLUtils::resetOpenGLState();
    }
    void releaseContext()
    {
#ifdef Q_OS_MACOS
        m_upscaler.reset();
#endif
        if (m_ctx)
            mpv_render_context_free(std::exchange(m_ctx, nullptr));
        m_reportedHeight = 0;
        m_reportedLoadId = 0;
    }

    void onFrameSwapped()
    {
        if (!std::exchange(m_videoFramePending, false))
            return;
        if (!m_lastSwap.isValid()) {
            m_lastSwap.start();
            return;
        }
        const qint64 gap = m_lastSwap.restart();
        if (gap <= m_gapThreshold)
            return;
        if (auto* target = m_target.data()) {
            QMetaObject::invokeMethod(target, [target, epoch = m_presentationEpoch, gap] {
                target->reportPresentationGap(epoch, gap);
            }, Qt::QueuedConnection);
        }
    }

#ifdef Q_OS_MACOS
    // mpv draws the frame small, about at the video's own size, and MetalFX
    // scales it up to the surface (or to the chosen height, then stretched).
    // False when there is nothing to scale up: draw as usual.
    bool renderWithMetalFx(GLint target)
    {
        const QSize out = m_pixels;
        if (m_videoSize.width() <= 0 || m_videoSize.height() <= 0 || out.isEmpty())
            return false;
        // Height the video is shown at inside the surface (letterboxed).
        const double shown = std::min<double>(out.height(),
                                              double(out.width()) * m_videoSize.height() / m_videoSize.width());
        const double goal = m_upscaleHeight > 0 ? std::min<double>(m_upscaleHeight, shown) : shown;
        const double factor = std::clamp(goal / m_videoSize.height(), 1.0, 3.0);
        if (factor < 1.05)
            return false;
        const QSize made = (QSizeF(out) * (goal / shown)).toSize();
        const QSize drawn = (QSizeF(made) / factor).toSize().expandedTo(QSize(1, 1));

        if (!m_upscaler)
            m_upscaler = std::make_unique<MetalFxUpscaler>();
        bool ok = m_upscaler->prepare(drawn, made);
        if (ok) {
            draw(int(m_upscaler->inputFramebuffer()), drawn, false);
            ok = m_upscaler->upscaleInto(GLuint(target), out);
            QQuickOpenGLUtils::resetOpenGLState();
        }
        if (!ok) {
            m_upscaler.reset();
            m_metalFx = false;
            if (m_target)
                QMetaObject::invokeMethod(m_target.data(), "renderUpscalerFailed", Qt::QueuedConnection);
            return false;
        }
        return true;
    }
#endif

    void createContext(MpvVideoItem* item, MpvPlayer* player)
    {
        mpv_opengl_init_params gl{getProcAddress, nullptr};
        mpv_render_param params[] = {
            {MPV_RENDER_PARAM_API_TYPE, const_cast<char*>(MPV_RENDER_API_TYPE_OPENGL)},
            {MPV_RENDER_PARAM_OPENGL_INIT_PARAMS, &gl},
            {MPV_RENDER_PARAM_INVALID, nullptr},
        };
        if (const int err = mpv_render_context_create(&m_ctx, player->handle(), params); err < 0) {
            qCCritical(lcTargets) << "Could not create the mpv render context:" << mpv_error_string(err);
            m_ctx = nullptr;
            return;
        }
        // mpv calls this from its own thread when a new frame is ready.
        mpv_render_context_set_update_callback(m_ctx, [](void* ctx) {
            QMetaObject::invokeMethod(static_cast<MpvVideoItem*>(ctx), &QQuickItem::update,
                                      Qt::QueuedConnection);
        }, item);
        // Which graphics chip draws the video: on a computer with two, the
        // built-in one is slower and uses shared memory.
        const char* renderer = nullptr;
        if (QOpenGLContext* ctx = QOpenGLContext::currentContext())
            renderer = reinterpret_cast<const char*>(ctx->functions()->glGetString(GL_RENDERER));
        qCInfo(lcTargets).noquote() << "mpv render context ready on"
                                    << (renderer ? QString::fromUtf8(renderer) : QStringLiteral("an unknown GPU"));
    }

    mpv_render_context* m_ctx = nullptr;
    QRectF m_rect;     // the item
    QSize m_pixels;    // the window
    int m_reportedHeight = 0;
    uint64_t m_pendingLoadId = 0;
    uint64_t m_reportedLoadId = 0;
    // Copied from the target in synchronize().
    QPointer<MpvPlayer> m_target;
    QMetaObject::Connection m_swapConnection;
    QElapsedTimer m_lastSwap;
    uint64_t m_presentationEpoch = 0;
    double m_gapThreshold = 0;
    bool m_videoFramePending = false;
    bool m_hasVideoOutput = false;
    bool m_covered = false;
    bool m_metalFx = false;
    int m_upscaleHeight = 0;
    QSize m_videoSize;
#ifdef Q_OS_MACOS
    std::unique_ptr<MetalFxUpscaler> m_upscaler;  // made the first time it is used
#endif
};

} // namespace

MpvVideoItem::MpvVideoItem(QQuickItem* parent)
    : QQuickItem(parent)
{
    setFlag(ItemHasContents);
}

void MpvVideoItem::setSession(PlaybackSession* session)
{
    if (session == m_session)
        return;
    QObject::disconnect(m_loadRequested);
    QObject::disconnect(m_stateChanged);
    m_session = session;
    if (auto* player = target())
        m_loadRequested = connect(player, &MpvPlayer::renderLoadRequested, this, &MpvVideoItem::update);
    if (session)
        m_stateChanged = connect(session, &PlaybackSession::stateChanged, this, &MpvVideoItem::update);
    emit sessionChanged();
    update();
}

void MpvVideoItem::setCovered(bool covered)
{
    if (!assign(m_covered, covered))
        return;
    emit coveredChanged();
    update();
}

MpvPlayer* MpvVideoItem::target() const
{
    return m_session ? qobject_cast<MpvPlayer*>(m_session->target()) : nullptr;
}

QSGNode* MpvVideoItem::updatePaintNode(QSGNode* node, UpdatePaintNodeData*)
{
    auto* renderer = static_cast<MpvRenderer*>(node);
    if (!renderer)
        renderer = new MpvRenderer;
    renderer->synchronize(this);
    renderer->markDirty(QSGNode::DirtyMaterial);
    return renderer;
}

void MpvVideoItem::useOpenGL()
{
    QQuickWindow::setGraphicsApi(QSGRendererInterface::OpenGL);
#ifdef Q_OS_MACOS
    // macOS gives a legacy 2.1 context unless asked; mpv wants 3.2 core or newer.
    QSurfaceFormat format = QSurfaceFormat::defaultFormat();
    format.setVersion(3, 2);
    format.setProfile(QSurfaceFormat::CoreProfile);
    QSurfaceFormat::setDefaultFormat(format);
#endif
}

} // namespace cj
