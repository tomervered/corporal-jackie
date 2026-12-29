# Files inside archives (RAR, ZIP, TAR) and Usenet posts, read in place and
# played through mpv's stream callback API as cjpack:// (README.md).
find_package(Qt6 REQUIRED COMPONENTS Network)
add_library(cj_packed STATIC
    Archives.cpp        Archives.h
    Usenet.cpp          Usenet.h
    PackedTransport.cpp PackedTransport.h
)
target_include_directories(cj_packed PUBLIC "${CMAKE_CURRENT_SOURCE_DIR}")
target_link_libraries(cj_packed
    PUBLIC  cj_common cj_session Qt6::Core Qt6::Network
    PRIVATE cj::mpv)
# Deflated ZIP members unpack with zlib, where the build has it; without it
# they are refused with a reason (stored members, the usual case, need none).
find_package(ZLIB QUIET)
if(ZLIB_FOUND)
    target_link_libraries(cj_packed PRIVATE ZLIB::ZLIB)
    target_compile_definitions(cj_packed PRIVATE CJ_HAVE_ZLIB)
endif()
