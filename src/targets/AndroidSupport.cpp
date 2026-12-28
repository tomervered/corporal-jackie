#include "AndroidSupport.h"

#include "Logging.h"
#include "Words.h"

#include <QCoreApplication>
#include <QHash>
#include <QJniEnvironment>
#include <QJniObject>

extern "C" {
#include <libavcodec/jni.h>
}

namespace cj {
namespace {
constexpr const char* kActivityClass = "com/tomervered/corporaljackie/JackieActivity";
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

bool isAndroidTv()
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

QList<std::pair<QString, QString>> androidDrives()
{
    // A line each for the name and the path.
    const QStringList lines = QJniObject::callStaticObjectMethod(kActivityClass, "drives", "()Ljava/lang/String;")
                                  .toString().split(QLatin1Char('\n'), Qt::SkipEmptyParts);
    QList<std::pair<QString, QString>> out;
    for (qsizetype i = 0; i + 1 < lines.size(); i += 2)
        out.append({lines.at(i), lines.at(i + 1)});
    return out;
}

bool androidStorageAllowed()
{
    return QJniObject::callStaticMethod<jboolean>(kActivityClass, "storageAllowed", "()Z");
}

void askAndroidStorage()
{
    QJniObject::callStaticMethod<void>(kActivityClass, "askStorage", "()V");
}

void leaveAndroidApp()
{
    withWindow([](const QJniObject& activity, const QJniObject&) {
        activity.callMethod<jboolean>("moveTaskToBack", "(Z)Z", true);
    });
}

bool openAndroidWith(const QString& url, const QString& title)
{
    const QJniObject activity = QNativeInterface::QAndroidApplication::context();
    if (!activity.isValid())
        return false;
    const QJniObject uri = QJniObject::callStaticObjectMethod("android/net/Uri", "parse", "(Ljava/lang/String;)Landroid/net/Uri;",
                                                              QJniObject::fromString(url).object<jstring>());
    const QJniObject action = QJniObject::fromString(QStringLiteral("android.intent.action.VIEW"));
    QJniObject intent("android/content/Intent", "(Ljava/lang/String;)V", action.object<jstring>());
    if (!uri.isValid() || !intent.isValid())
        return false;
    intent.callObjectMethod("setDataAndType", "(Landroid/net/Uri;Ljava/lang/String;)Landroid/content/Intent;",
                            uri.object(), QJniObject::fromString(QStringLiteral("video/*")).object<jstring>());
    intent.callObjectMethod("putExtra", "(Ljava/lang/String;Ljava/lang/String;)Landroid/content/Intent;",
                            QJniObject::fromString(QStringLiteral("title")).object<jstring>(),
                            QJniObject::fromString(title).object<jstring>());
    const QJniObject chooser = QJniObject::callStaticObjectMethod(
        "android/content/Intent", "createChooser", "(Landroid/content/Intent;Ljava/lang/CharSequence;)Landroid/content/Intent;",
        intent.object(), QJniObject::fromString(words("Open with")).object<jstring>());
    if (!chooser.isValid())
        return false;
    QJniEnvironment env;
    activity.callMethod<void>("startActivity", "(Landroid/content/Intent;)V", chooser.object());
    if (env.checkAndClearExceptions()) {
        qCWarning(lcTargets) << "No app took the video";
        return false;
    }
    return true;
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

namespace {
std::function<void(const QString&, int)> g_textEdited;
std::function<void(const QString&, bool)> g_textDone;

QString fromJava(JNIEnv* env, jstring text)
{
    const char* chars = text ? env->GetStringUTFChars(text, nullptr) : nullptr;
    const QString out = chars ? QString::fromUtf8(chars) : QString();
    if (chars)
        env->ReleaseStringUTFChars(text, chars);
    return out;
}

void JNICALL textEdited(JNIEnv* env, jclass, jstring text, jint cursor)
{
    QMetaObject::invokeMethod(qApp, [t = fromJava(env, text), cursor] {
        if (g_textEdited)
            g_textEdited(t, cursor);
    }, Qt::QueuedConnection);
}

void JNICALL textDone(JNIEnv* env, jclass, jstring text, jboolean accepted)
{
    QMetaObject::invokeMethod(qApp, [t = fromJava(env, text), accepted] {
        auto done = std::move(g_textDone);
        g_textDone = nullptr;
        g_textEdited = nullptr;
        if (done)
            done(t, accepted);
    }, Qt::QueuedConnection);
}
} // namespace

void editAndroidText(const QString& text, const QString& hint, const QRect& rect, double textPx, bool search,
                     std::function<void(const QString&, int)> edited, std::function<void(const QString&, bool)> done)
{
    static bool registered = false;
    if (!registered) {
        registered = true;
        const JNINativeMethod methods[] = {
            {"nativeTextEdited", "(Ljava/lang/String;I)V", reinterpret_cast<void*>(textEdited)},
            {"nativeTextDone", "(Ljava/lang/String;Z)V", reinterpret_cast<void*>(textDone)},
        };
        QJniEnvironment env;
        if (!env.registerNativeMethods(kActivityClass, methods, 2))
            qCWarning(lcTargets) << "TV text box not found in the APK";
    }
    g_textEdited = std::move(edited);
    g_textDone = std::move(done);
    QJniObject::callStaticMethod<void>(kActivityClass, "editText",
                                       "(Ljava/lang/String;Ljava/lang/String;IIIIFZ)V",
                                       QJniObject::fromString(text).object<jstring>(),
                                       QJniObject::fromString(hint).object<jstring>(), jint(rect.x()), jint(rect.y()),
                                       jint(rect.width()), jint(rect.height()), jfloat(textPx), jboolean(search));
}

bool androidChipDecodes(const QByteArray& codec)
{
    static const QHash<QByteArray, const char*> types = {
        {"h264", "video/avc"}, {"hevc", "video/hevc"}, {"mpeg2video", "video/mpeg2"}, {"mpeg4", "video/mp4v-es"},
        {"vp8", "video/x-vnd.on2.vp8"}, {"vp9", "video/x-vnd.on2.vp9"}, {"av1", "video/av01"},
    };
    const char* type = types.value(codec);
    return type && QJniObject::callStaticMethod<jboolean>(kActivityClass, "chipDecodes", "(Ljava/lang/String;)Z",
                                                          QJniObject::fromString(QLatin1String(type)).object<jstring>());
}

} // namespace cj
