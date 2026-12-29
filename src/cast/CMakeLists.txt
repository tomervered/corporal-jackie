# Casting to Chromecast and Google TV devices: discovery (mDNS), the Cast v2
# channel, the media server the device reads from, and the playback target
# (README.md).
find_package(Qt6 REQUIRED COMPONENTS Network)
add_library(cj_cast STATIC
    CastProtocol.cpp  CastProtocol.h
    CastDiscovery.cpp CastDiscovery.h
    CastChannel.cpp   CastChannel.h
    CastServer.cpp    CastServer.h
    CastTarget.cpp    CastTarget.h
    WebVtt.cpp        WebVtt.h
)
target_include_directories(cj_cast PUBLIC "${CMAKE_CURRENT_SOURCE_DIR}")
target_link_libraries(cj_cast PUBLIC cj_common cj_session Qt6::Core Qt6::Network)
