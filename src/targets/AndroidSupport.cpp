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

// Runs `use(activity, window)` on Android's main thread, if there is a window.
template <typename Use>
void withWindow(Use use)
{
    QNativeInterface::QAndroidApplication::runOnAndroidMainThread([use] {
        const QJniObject activity = QNativeInterface::QAndroidApplication::context();
        if (!activity.isValid())
            return;
        const QJniObject window = activity.callObjectMethod("getWindow", "()Landroid/view/Window;");
        if (window.isValid())
            use(activity, window);
    });
}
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
    withWindow([on](const QJniObject&, const QJniObject& window) {
        window.callMethod<void>(on ? "addFlags" : "clearFlags", "(I)V", kFlagKeepScreenOn);
    });
}

void requestAndroidOrientation(int orientation)
{
    withWindow([orientation](const QJniObject& activity, const QJniObject& window) {
        activity.callMethod<void>("setRequestedOrientation", "(I)V", orientation);
        // Draw into the camera cut-out's edge too (LAYOUT_IN_DISPLAY_CUTOUT_MODE
        // _SHORT_EDGES): otherwise a phone held sideways leaves a black strip
        // beside the video. The pages keep out of it through the safe margins.
        QJniObject attrs = window.callObjectMethod("getAttributes", "()Landroid/view/WindowManager$LayoutParams;");
        if (!attrs.isValid() || attrs.getField<jint>("layoutInDisplayCutoutMode") == 1)
            return;
        attrs.setField<jint>("layoutInDisplayCutoutMode", 1);
        window.callMethod<void>("setAttributes", "(Landroid/view/WindowManager$LayoutParams;)V", attrs.object());
    });
}

void performAndroidHaptic(int feedback)
{
    withWindow([feedback](const QJniObject&, const QJniObject& window) {
        const QJniObject view = window.callObjectMethod("getDecorView", "()Landroid/view/View;");
        if (view.isValid())
            view.callMethod<jboolean>("performHapticFeedback", "(I)Z", feedback);
    });
}

void showAndroidKeyboard()
{
    // Qt asks for the keyboard through the window's insets controller on
    // Android 11 and later. On an Android TV 12 box (Mi Box S, Tomer,
    // 2026-12-25) that showed nothing after the remote's OK on a field;
    // the older call on the focused view does.
    // AppField calls this a few times, 250 ms apart, while the keyboard
    // stays hidden, so Qt's editor has Android's focus by then.
    withWindow([](const QJniObject& activity, const QJniObject&) {
        const QJniObject view = activity.callObjectMethod("getCurrentFocus", "()Landroid/view/View;");
        if (!view.isValid()) {
            qCInfo(lcTargets) << "Keyboard: no view has Android's focus";
            return;
        }
        const bool editor = view.callMethod<jboolean>("onCheckIsTextEditor", "()Z");
        const QJniObject name = QJniObject::fromString(QStringLiteral("input_method"));
        const QJniObject imm = activity.callObjectMethod("getSystemService", "(Ljava/lang/String;)Ljava/lang/Object;",
                                                         name.object<jstring>());
        if (!imm.isValid())
            return;
        if (editor)
            imm.callMethod<void>("restartInput", "(Landroid/view/View;)V", view.object());
        const bool shown = imm.callMethod<jboolean>("showSoftInput", "(Landroid/view/View;I)Z", view.object(), jint(0));
        qCInfo(lcTargets).noquote() << "Keyboard: asked Android on"
            << view.callObjectMethod("getClass", "()Ljava/lang/Class;").callObjectMethod<jstring>("getName").toString()
            << (editor ? "(an editor)" : "(not an editor)") << (shown ? "shown" : "not shown");
    });
}

} // namespace cj
