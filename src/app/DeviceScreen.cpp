#include "DeviceScreen.h"

#ifdef Q_OS_ANDROID
#include "AndroidSupport.h"
#endif

namespace cj {

void DeviceScreen::requestOrientation(const QString& way)
{
#ifdef Q_OS_ANDROID
    // ActivityInfo.SCREEN_ORIENTATION_*: sensor landscape (either side up),
    // sensor portrait, unspecified.
    requestAndroidOrientation(way == QLatin1String("landscape") ? 6 : way == QLatin1String("portrait") ? 7 : -1);
#else
    Q_UNUSED(way);
#endif
}

} // namespace cj
