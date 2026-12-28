#include "DeviceScreen.h"

#ifdef Q_OS_ANDROID
#include "AndroidSupport.h"

#include <QGuiApplication>
#include <QPointer>
#include <QScreen>
#endif

namespace cj {

void DeviceScreen::requestOrientation(const QString& way)
{
#ifdef Q_OS_ANDROID
    // ActivityInfo.SCREEN_ORIENTATION_*: sensor landscape (either side up),
    // sensor portrait, sensor (turns with the phone), unspecified.
    requestAndroidOrientation(way == QLatin1String("landscape") ? 6 : way == QLatin1String("portrait") ? 7
                              : way == QLatin1String("auto") ? 4 : -1);
#else
    Q_UNUSED(way);
#endif
}

void DeviceScreen::haptic(const QString& kind)
{
#ifdef Q_OS_ANDROID
    // HapticFeedbackConstants.CLOCK_TICK and VIRTUAL_KEY.
    performAndroidHaptic(kind == QLatin1String("tick") ? 4 : 1);
#else
    Q_UNUSED(kind);
#endif
}

void DeviceScreen::leaveApp()
{
#ifdef Q_OS_ANDROID
    leaveAndroidApp();
#endif
}

void DeviceScreen::editText(const QString& text, const QString& hint, double x, double y, double width,
                            double height, double textPx, bool search)
{
#ifdef Q_OS_ANDROID
    // Android's views count real pixels.
    const QScreen* screen = QGuiApplication::primaryScreen();
    const double ratio = screen ? screen->devicePixelRatio() : 1;
    const QRect rect(qRound(x * ratio), qRound(y * ratio), qRound(width * ratio), qRound(height * ratio));
    QPointer<DeviceScreen> self(this);
    editAndroidText(text, hint, rect, textPx * ratio, search,
                    [self](const QString& t, int cursor) { if (self) emit self->textEdited(t, cursor); },
                    [self](const QString& t, bool accepted) { if (self) emit self->textDone(t, accepted); });
#else
    Q_UNUSED(hint); Q_UNUSED(x); Q_UNUSED(y); Q_UNUSED(width); Q_UNUSED(height); Q_UNUSED(textPx); Q_UNUSED(search);
    emit textDone(text, false);
#endif
}

} // namespace cj
