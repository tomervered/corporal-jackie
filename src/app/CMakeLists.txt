# Everything but the window, as a library the tests link too.
add_library(cj_app STATIC PlayerApplication.cpp PlayerApplication.h KeyedListModel.cpp KeyedListModel.h Preferences.cpp Preferences.h Caches.cpp Caches.h
            Downloads.cpp Downloads.h DownloadFiles.cpp DownloadFiles.h DesktopIntegration.cpp DesktopIntegration.h
            LinkInbox.cpp LinkInbox.h)
target_include_directories(cj_app PUBLIC ${CMAKE_CURRENT_SOURCE_DIR})
target_link_libraries(cj_app PUBLIC cj_common cj_session cj_targets cj_transports cj_sources cj_storage
                      Qt6::Gui Qt6::Network Qt6::Qml)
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
    find_package(Qt6 REQUIRED COMPONENTS GuiPrivate)
    target_link_libraries(corporal-jackie PRIVATE Qt6::GuiPrivate)
endif()

install(TARGETS corporal-jackie
    BUNDLE  DESTINATION .
    RUNTIME DESTINATION bin)
