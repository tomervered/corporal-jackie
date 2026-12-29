# Everything but the window, as a library the tests link too.
add_library(cj_app STATIC PlayerApplication.cpp PlayerApplication.h KeyedListModel.cpp KeyedListModel.h Preferences.cpp Preferences.h Caches.cpp Caches.h
            Downloads.cpp Downloads.h DownloadFiles.cpp DownloadFiles.h DeviceScreen.cpp DeviceScreen.h
            DesktopIntegration.cpp DesktopIntegration.h LinkInbox.cpp LinkInbox.h InputRouter.cpp InputRouter.h
            Languages.cpp Languages.h PlayerRing.cpp PlayerRing.h
            FilePicker.cpp FilePicker.h FileList.cpp FileList.h ExternalPlayer.cpp ExternalPlayer.h
            Casting.cpp Casting.h)
# The app's words in other languages (Languages.h), one file each.
file(GLOB CJ_WORD_FILES CONFIGURE_DEPENDS ${PROJECT_SOURCE_DIR}/i18n/*.json)
qt_add_resources(cj_app i18n PREFIX /i18n BASE ${PROJECT_SOURCE_DIR}/i18n FILES ${CJ_WORD_FILES})
target_include_directories(cj_app PUBLIC ${CMAKE_CURRENT_SOURCE_DIR})
target_link_libraries(cj_app PUBLIC cj_common cj_session cj_targets cj_transports cj_packed cj_cast cj_sources cj_storage
                      Qt6::Gui Qt6::Network Qt6::Qml Qt6::Quick)
if(TARGET SDL3::SDL3)   # gamepads (cmake/Dependencies.cmake)
    target_link_libraries(cj_app PRIVATE SDL3::SDL3)
    target_compile_definitions(cj_app PRIVATE CJ_HAVE_SDL3)
endif()
# The system file dialogs (FilePicker) come through Qt's platform code. Linux
# distributions pack those headers apart (qt6-base-private-dev); without them
# a development build there has no file dialogs.
find_package(Qt6 QUIET OPTIONAL_COMPONENTS GuiPrivate)
get_target_property(cj_qt_private Qt6::GuiPrivate INTERFACE_INCLUDE_DIRECTORIES)
find_path(CJ_QT_PLATFORM_HEADERS qpa/qplatformtheme.h HINTS ${cj_qt_private} NO_DEFAULT_PATH)
if(CJ_QT_PLATFORM_HEADERS OR NOT CMAKE_SYSTEM_NAME STREQUAL "Linux")
    target_link_libraries(cj_app PRIVATE Qt6::GuiPrivate)
endif()
if(WIN32)
    target_link_libraries(cj_app PRIVATE shell32)  # SHChangeNotify (DesktopIntegration)
endif()

qt_add_executable(corporal-jackie WIN32 MACOSX_BUNDLE main.cpp)

include(${PROJECT_SOURCE_DIR}/src/ui/QmlFiles.cmake)
cj_add_ui_module(corporal-jackie)

set_target_properties(corporal-jackie PROPERTIES
    OUTPUT_NAME                    "CorporalJackie"
    MACOSX_BUNDLE_BUNDLE_NAME      "${CJ_APP_NAME}"
    MACOSX_BUNDLE_GUI_IDENTIFIER   "${CJ_BUNDLE_ID}"
    MACOSX_BUNDLE_BUNDLE_VERSION   "${PROJECT_VERSION}"
    MACOSX_BUNDLE_SHORT_VERSION_STRING "${PROJECT_VERSION}"
)

target_link_libraries(corporal-jackie PRIVATE cj_app Qt6::Gui Qt6::Qml Qt6::Quick)

# Remove unreachable code from the shipped player at link time.
if(APPLE)
    target_link_options(corporal-jackie PRIVATE "$<$<CONFIG:Release>:LINKER:-dead_strip>")
elseif(MINGW)
    target_link_options(corporal-jackie PRIVATE "$<$<CONFIG:Release>:LINKER:--gc-sections>")
endif()

# The file icon: Explorer reads it from the .exe, Finder from the bundle.
if(WIN32)
    target_sources(corporal-jackie PRIVATE ${PROJECT_SOURCE_DIR}/packaging/icons/corporal-jackie.rc)
elseif(APPLE)
    set(cj_icns ${PROJECT_SOURCE_DIR}/packaging/icons/corporal-jackie.icns)
    target_sources(corporal-jackie PRIVATE ${cj_icns})
    set_source_files_properties(${cj_icns} PROPERTIES MACOSX_PACKAGE_LOCATION Resources)
    set_target_properties(corporal-jackie PROPERTIES MACOSX_BUNDLE_ICON_FILE corporal-jackie.icns)
endif()

if(WIN32)
    target_link_libraries(corporal-jackie PRIVATE Qt6::GuiPrivate)
endif()

# Android (phones, tablets and Android TV): one APK. The manifest, launcher
# icon and TV banner are in packaging/android; libmpv (with FFmpeg
# inside) goes into the APK beside the app.
if(ANDROID)
    qt_policy(SET QTP0002 NEW)
    string(REPLACE "." ";" _cj_v "${PROJECT_VERSION}")
    list(GET _cj_v 0 _cj_major)
    list(GET _cj_v 1 _cj_minor)
    list(GET _cj_v 2 _cj_patch)
    math(EXPR _cj_version_code "${_cj_major} * 10000 + ${_cj_minor} * 100 + ${_cj_patch}")
    set(_cj_mpv_libs "${MPV_LIBRARY_DIRS}/libmpv.so")
    # Qt finds no OpenSSL on Android, and https (add-ons, posters) fails with
    # "TLS initialization failed" without one. CJ_ANDROID_OPENSSL_DIR is a
    # folder with libssl_3.so and libcrypto_3.so (KDAB's android_openssl).
    set(CJ_ANDROID_OPENSSL_DIR "" CACHE PATH "Folder with libssl_3.so and libcrypto_3.so for the APK")
    if(NOT EXISTS "${CJ_ANDROID_OPENSSL_DIR}/libssl_3.so")
        message(FATAL_ERROR "Set CJ_ANDROID_OPENSSL_DIR to a folder with libssl_3.so and libcrypto_3.so")
    endif()
    list(APPEND _cj_mpv_libs "${CJ_ANDROID_OPENSSL_DIR}/libcrypto_3.so" "${CJ_ANDROID_OPENSSL_DIR}/libssl_3.so")
    set_target_properties(corporal-jackie PROPERTIES
        QT_ANDROID_APP_NAME            "${CJ_APP_NAME}"
        QT_ANDROID_PACKAGE_SOURCE_DIR  "${PROJECT_SOURCE_DIR}/packaging/android"
        QT_ANDROID_MIN_SDK_VERSION     28
        QT_ANDROID_TARGET_SDK_VERSION  36
        QT_ANDROID_VERSION_NAME        "${CJ_VERSION_LABEL}"
        QT_ANDROID_VERSION_CODE        ${_cj_version_code}
        QT_ANDROID_EXTRA_LIBS          "${_cj_mpv_libs}")
    # Plugins the app never loads: QML debugging, image formats posters never
    # use and the off-screen platform (the desktop packages leave out the same).
    qt_import_plugins(corporal-jackie
        EXCLUDE Qt::QICNSPlugin Qt::QTgaPlugin Qt::QTiffPlugin Qt::QWbmpPlugin Qt::QOffscreenIntegrationPlugin
        EXCLUDE_BY_TYPE qmltooling)
endif()

install(TARGETS corporal-jackie
    BUNDLE  DESTINATION .
    RUNTIME DESTINATION bin
    LIBRARY DESTINATION lib)  # Android builds the app as a library inside the APK
