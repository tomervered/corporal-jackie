#include "AndroidSupport.h"

#include "Logging.h"

#include <QCoreApplication>
#include <QJniEnvironment>
#include <QJniObject>

extern "C" {
#include <libavcodec/jni.h>
}

namespace cj {
namespace {
constexpr jint kFlagKeepScreenOn = 0x00000080;  // WindowManager.LayoutParams.FLAG_KEEP_SCREEN_ON
} // namespace

void prepareMpvForAndroid()
{
    static bool done = false;
    if (done)
        return;
    done = true;

    QJniEnvironment env;
    if (av_jni_set_java_vm(env.javaVM(), nullptr) < 0)
        qCWarning(lcTargets) << "FFmpeg did not take the Java VM; hardware decoding is off";

    // FFmpeg keeps the context for the life of the app, so give it a global
    // reference of its own.
    const QJniObject context = QNativeInterface::QAndroidApplication::context();
    if (context.isValid()) {
        jobject global = env->NewGlobalRef(context.object());
        if (av_jni_set_android_app_ctx(global, nullptr) < 0)
            qCWarning(lcTargets) << "FFmpeg did not take the Android context";
    }
}

void keepAndroidScreenOn(bool on)
{
    QNativeInterface::QAndroidApplication::runOnAndroidMainThread([on] {
        const QJniObject activity = QNativeInterface::QAndroidApplication::context();
        if (!activity.isValid())
            return;
        const QJniObject window = activity.callObjectMethod("getWindow", "()Landroid/view/Window;");
        if (!window.isValid())
            return;
        window.callMethod<void>(on ? "addFlags" : "clearFlags", "(I)V", kFlagKeepScreenOn);
    });
}

void requestAndroidOrientation(int orientation)
{
    QNativeInterface::QAndroidApplication::runOnAndroidMainThread([orientation] {
        const QJniObject activity = QNativeInterface::QAndroidApplication::context();
        if (!activity.isValid())
            return;
        activity.callMethod<void>("setRequestedOrientation", "(I)V", orientation);
        // Draw into the camera cut-out's edge too (LAYOUT_IN_DISPLAY_CUTOUT_MODE
        // _SHORT_EDGES): otherwise a phone held sideways leaves a black strip
        // beside the video. The pages keep out of it through the safe margins.
        const QJniObject window = activity.callObjectMethod("getWindow", "()Landroid/view/Window;");
        if (!window.isValid())
            return;
        QJniObject attrs = window.callObjectMethod("getAttributes", "()Landroid/view/WindowManager$LayoutParams;");
        if (!attrs.isValid() || attrs.getField<jint>("layoutInDisplayCutoutMode") == 1)
            return;
        attrs.setField<jint>("layoutInDisplayCutoutMode", 1);
        window.callMethod<void>("setAttributes", "(Landroid/view/WindowManager$LayoutParams;)V", attrs.object());
    });
}

void performAndroidHaptic(int feedback)
{
    QNativeInterface::QAndroidApplication::runOnAndroidMainThread([feedback] {
        const QJniObject activity = QNativeInterface::QAndroidApplication::context();
        if (!activity.isValid())
            return;
        const QJniObject window = activity.callObjectMethod("getWindow", "()Landroid/view/Window;");
        if (!window.isValid())
            return;
        const QJniObject view = window.callObjectMethod("getDecorView", "()Landroid/view/View;");
        if (view.isValid())
            view.callMethod<jboolean>("performHapticFeedback", "(I)Z", feedback);
    });
}

} // namespace cj
