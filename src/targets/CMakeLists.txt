find_package(Qt6 REQUIRED COMPONENTS Network OpenGL Quick)

add_library(cj_targets STATIC
    MpvPlayer.cpp    MpvPlayer.h
    PlayerKeyboard.cpp
    ScopedHttp.cpp   ScopedHttp.h
    MpvVideoItem.cpp MpvVideoItem.h
    SleepBlocker.cpp SleepBlocker.h
    GraphicsCards.cpp GraphicsCards.h
)
# AMD FSR 1 and CAS (MIT), Snapdragon GSR 1 (BSD-3-Clause) and Anime4K (MIT)
# as mpv user shaders; see each file's header.
qt_add_resources(cj_targets "cj_shaders" PREFIX "/cj" FILES
    shaders/fsr1.glsl shaders/sgsr1.glsl shaders/cas.glsl shaders/anime4k_upscale_s.glsl)
target_include_directories(cj_targets PUBLIC "${CMAKE_CURRENT_SOURCE_DIR}")
target_link_libraries(cj_targets
    PUBLIC  cj_common cj_session Qt6::Core Qt6::Network Qt6::Quick Qt6::OpenGL
    PRIVATE cj::mpv)

if(WIN32)
    # mpv's own video window (docs/NATIVE_VIDEO.md)
    target_sources(cj_targets PRIVATE NativeVideoWindow.cpp NativeVideoWindow.h)
    target_link_libraries(cj_targets PRIVATE dxgi dwmapi ole32 uuid)  # the graphics cards (GraphicsCards.cpp); window borders and the taskbar button (NativeVideoWindow.cpp)
endif()

if(ANDROID)
    # FFmpeg's JNI hooks (AndroidSupport.cpp); libavcodec comes with libmpv.
    target_sources(cj_targets PRIVATE AndroidSupport.cpp AndroidSupport.h)
    target_link_libraries(cj_targets PRIVATE cj::avcodec)
endif()

if(APPLE)
    target_link_libraries(cj_targets PRIVATE "-framework IOKit" "-framework CoreFoundation")
    # Apple MetalFX upscaling. MetalFX is weak-linked: on macOS 12 the
    # option is simply not offered.
    target_sources(cj_targets PRIVATE MetalFxUpscaler.mm MetalFxUpscaler.h)
    set_source_files_properties(MetalFxUpscaler.mm PROPERTIES COMPILE_OPTIONS "-fobjc-arc")
    target_link_libraries(cj_targets PRIVATE
        "-framework Metal" "-framework IOSurface" "-framework OpenGL" "-weak_framework MetalFX")
endif()
