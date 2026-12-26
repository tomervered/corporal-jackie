#include "AndroidVideo.h"

#include "Assign.h"
#include "Logging.h"
#include "MpvPlayer.h"

#include <QGuiApplication>
#include <QJniEnvironment>
#include <QJniObject>
#include <QQuickWindow>

#include <mutex>

namespace cj {
namespace {
constexpr const char* kActivityClass = "com/tomervered/corporaljackie/JackieActivity";

std::mutex g_lock;             // the player below, against Android's thread
MpvPlayer* g_player = nullptr;
jobject g_surface = nullptr;

// Android's main thread. The old surface dies when this returns, so mpv is
// out of it by then (setSurface waits).
void JNICALL videoSurface(JNIEnv* env, jclass, jobject surface, jint width, jint height)
{
    std::lock_guard lock(g_lock);
    if (!g_player)
        return;
    if (surface && g_surface && env->IsSameObject(surface, g_surface)) {
        g_player->setSurface(reinterpret_cast<intptr_t>(g_surface), {width, height});
        return;
    }
    const jobject before = g_surface;
    g_surface = surface ? env->NewGlobalRef(surface) : nullptr;
    g_player->setSurface(reinterpret_cast<intptr_t>(g_surface), {width, height});
    if (before)
        env->DeleteGlobalRef(before);
}
} // namespace

void AndroidVideo::prepareGraphics()
{
    QQuickWindow::setDefaultAlphaBuffer(true);
}

AndroidVideo::AndroidVideo(MpvPlayer* player) : m_player(player)
{
    connect(player, &MpvPlayer::outputChanged, this, &AndroidVideo::follow);
    connect(player, &MpvPlayer::pictureShown, this, [this](bool shown) {
        if (assign(m_showing, shown))
            emit showingChanged();
    });
    connect(player, &MpvPlayer::subtitleTextChanged, this, [this](const QString& text) {
        if (assign(m_text, text))
            emit subtitleChanged();
    });

    {
        std::lock_guard lock(g_lock);
        g_player = player;
    }
    const JNINativeMethod methods[] = {
        {"nativeVideoSurface", "(Landroid/view/Surface;II)V", reinterpret_cast<void*>(videoSurface)},
    };
    QJniEnvironment env;
    if (!env.registerNativeMethods(kActivityClass, methods, 1))
        qCWarning(lcTargets) << "Video layer not found in the APK";
    QJniObject::callStaticMethod<void>(kActivityClass, "openVideoLayer", "()V");
}

AndroidVideo::~AndroidVideo()
{
    std::lock_guard lock(g_lock);
    g_player->setSurface(0, {});
    g_player = nullptr;
}

QString AndroidVideo::subtitle() const
{
    return m_player->drawsDirectly() ? m_text : QString();
}

bool AndroidVideo::pictureFixed() const
{
    return m_player->tooBigToDraw();
}

bool AndroidVideo::pictureSubtitleHidden() const
{
    return m_player->drawsDirectly();
}

void AndroidVideo::setArea(const QRectF& area)
{
    // With no video the QML's surface shrinks to a point; the layer waits
    // as it is.
    if (area.width() >= 2 && area.height() >= 2 && assign(m_area, area))
        follow();
}

QRectF AndroidVideo::place(QRectF area, QSizeF picture, const QString& fit)
{
    if (picture.isEmpty() || fit == QLatin1String("stretch"))
        return area;
    QRectF placed({}, picture.scaled(area.size(), fit == QLatin1String("crop") ? Qt::KeepAspectRatioByExpanding
                                                                                 : Qt::KeepAspectRatio));
    placed.moveCenter(area.center());
    return placed;
}

void AndroidVideo::follow()
{
    if (m_area.isEmpty())
        return;
    // mpv's renderer takes the whole area and does the fitting itself.
    m_picture = m_player->drawsDirectly() ? place(m_area, m_player->displaySize(), m_player->screenFit()) : m_area;
    const double dpr = qGuiApp->devicePixelRatio();
    const QRect layer(qRound(m_picture.x() * dpr), qRound(m_picture.y() * dpr), qRound(m_picture.width() * dpr),
                      qRound(m_picture.height() * dpr));
    if (assign(m_layer, layer))
        QJniObject::callStaticMethod<void>(kActivityClass, "placeVideo", "(IIII)V", jint(layer.x()), jint(layer.y()),
                                           jint(layer.width()), jint(layer.height()));
    emit pictureChanged();
    emit subtitleChanged();
}

} // namespace cj
