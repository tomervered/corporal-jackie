#include "SleepBlocker.h"

#include "Assign.h"
#include "Logging.h"

#if defined(_WIN32)
#  include <windows.h>
#elif defined(__APPLE__)
#  include <IOKit/pwr_mgt/IOPMLib.h>
#elif defined(__ANDROID__)
#  include "AndroidSupport.h"
#endif

namespace cj {

void SleepBlocker::setActive(bool active)
{
    if (!assign(m_active, active))
        return;

#if defined(_WIN32)
    SetThreadExecutionState(active ? (ES_CONTINUOUS | ES_DISPLAY_REQUIRED | ES_SYSTEM_REQUIRED)
                                   : ES_CONTINUOUS);
#elif defined(__APPLE__)
    if (active) {
        IOPMAssertionCreateWithName(kIOPMAssertionTypeNoDisplaySleep, kIOPMAssertionLevelOn,
                                    CFSTR("Corporal Jackie is playing a video"), &m_assertion);
    } else if (m_assertion) {
        IOPMAssertionRelease(m_assertion);
        m_assertion = 0;
    }
#elif defined(__ANDROID__)
    keepAndroidScreenOn(active);
#endif
    qCDebug(lcTargets) << "Sleep blocking" << (active ? "on" : "off");
}

} // namespace cj
