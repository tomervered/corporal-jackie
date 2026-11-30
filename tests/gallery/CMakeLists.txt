# Its own folder: a QML module's output folder can serve only one target.
qt_add_executable(ui_gallery ui_gallery.cpp ../FakeHttpServer.h ../FakeTarget.h)
target_link_libraries(ui_gallery PRIVATE cj_common cj_app Qt6::Test Qt6::Gui Qt6::Quick)
target_include_directories(ui_gallery PRIVATE ${CMAKE_CURRENT_SOURCE_DIR}/..)
cj_add_ui_module(ui_gallery)
