#include "DeviceScreen.h"

#ifdef Q_OS_ANDROID
#include "AndroidSupport.h"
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

void DeviceScreen::showKeyboard()
{
#ifdef Q_OS_ANDROID
    showAndroidKeyboard();
#endif
}

} // namespace cj
