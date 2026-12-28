#pragma once

#include "AppInfo.h"

#include <QtGlobal>

namespace cj {

// The light version, for weak boxes such as the Mi Box S (32-bit Android
// TV, OpenGL ES 2 graphics): the 32-bit Android build out of the box, any
// build with CJ_LIGHT=1 in the environment. It draws less (no shaders on
// the posters, no glow, no animations, plain text drawing) and plays video
// the cheap way (mpv's fast profile).
inline bool lightVersion()
{
    static const bool on = app::kLightBuild || qEnvironmentVariableIntValue("CJ_LIGHT") == 1;
    return on;
}

} // namespace cj
