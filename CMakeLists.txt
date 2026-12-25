cmake_minimum_required(VERSION 3.21)

project(CorporalJackie
    VERSION 0.4.5
    DESCRIPTION "A native media player that streams torrents"
    LANGUAGES CXX)
if(APPLE)
    enable_language(OBJCXX)  # MetalFX upscaling (src/targets/MetalFxUpscaler.mm)
endif()
if(WIN32)
    enable_language(RC)  # the .exe's icon (packaging/icons/corporal-jackie.rc)
endif()

set(CMAKE_CXX_STANDARD 20)
set(CMAKE_CXX_STANDARD_REQUIRED ON)
set(CMAKE_CXX_EXTENSIONS OFF)

list(APPEND CMAKE_MODULE_PATH "${CMAKE_CURRENT_SOURCE_DIR}/cmake")

# App identity, used by the code and by packaging.
# The version people see. project(VERSION) takes numbers only, so a
# pre-release letter goes here; keep the numbers in step with it.
set(CJ_VERSION_LABEL   "0.4.5")
set(CJ_APP_NAME        "Corporal Jackie")
set(CJ_APP_ID          "corporal-jackie")
set(CJ_ORG_DOMAIN      "tomervered.com")
set(CJ_BUNDLE_ID       "com.tomervered.corporaljackie")

option(CJ_BUILD_TESTS "Build the test suite" ON)
# The light version: fewer effects, simpler drawing and a lighter video
# path, for weak boxes such as the Mi Box S (Tomer, 2026-12-25: the 32-bit
# Android build is the light one out of the box). CJ_LIGHT=1 in the
# environment turns it on in any build, for testing.
if(ANDROID AND ANDROID_ABI STREQUAL "armeabi-v7a")
    set(_cj_light_default ON)
else()
    set(_cj_light_default OFF)
endif()
option(CJ_LIGHT "Build the light version (weak TV boxes)" ${_cj_light_default})
if(CJ_LIGHT)
    set(CJ_LIGHT_VALUE true)
else()
    set(CJ_LIGHT_VALUE false)
endif()
option(CJ_WARNINGS_AS_ERRORS "Fail the build on any compiler warning (CI)" OFF)
option(CJ_SANITIZE "Build with AddressSanitizer and UndefinedBehaviorSanitizer" OFF)
option(CJ_SANITIZE_THREAD "Build with ThreadSanitizer (data races)" OFF)
option(CJ_FUZZ "Build the libFuzzer parser target (clang only; implies ASan and UBSan)" OFF)

# Not with MinGW: its linker drops boost.asio code that the (non-LTO)
# libtorrent library still points to ("defined in discarded section").
if(MINGW)
    set(_cj_lto_default OFF)
else()
    set(_cj_lto_default ON)
endif()
option(CJ_LTO "Optimize across files when linking (release builds)" ${_cj_lto_default})

find_package(Qt6 6.4 REQUIRED COMPONENTS Core Gui Network Qml Quick)

# Link-time optimization: the compiler sees the whole program at the link and
# drops code nothing calls (the player is about 5% smaller, 0.4.4 on Linux).
# Release builds only; sanitizer builds keep the plain link.
if(CJ_LTO AND CMAKE_BUILD_TYPE STREQUAL "Release" AND NOT CJ_SANITIZE AND NOT CJ_SANITIZE_THREAD AND NOT CJ_FUZZ)
    include(CheckIPOSupported)
    check_ipo_supported(RESULT _cj_lto OUTPUT _cj_lto_why LANGUAGES CXX)
    if(_cj_lto)
        set(CMAKE_INTERPROCEDURAL_OPTIMIZATION ON)
    else()
        message(STATUS "No link-time optimization: ${_cj_lto_why}")
    endif()
endif()
# The player's own code is built small: the heavy work (video, torrents,
# drawing) is in libraries with their own settings. Not on Windows, where
# MSYS2's C++ library lacks a function that -Os calls.
if(NOT MINGW)
    string(REPLACE "-O3" "-Os" CMAKE_CXX_FLAGS_RELEASE "${CMAKE_CXX_FLAGS_RELEASE}")
endif()
include(Dependencies)   # libmpv, libtorrent-rasterbar, SQLite

set(CMAKE_AUTOMOC ON)

# Same Asio settings as the libtorrent build (third_party/libtorrent/build.sh).
if(WIN32)
    add_compile_definitions(BOOST_ASIO_DISABLE_IOCP FD_SETSIZE=1024)
endif()

# Our own code only: the dependencies are found as installed packages, and
# Qt's headers are system headers, so their warnings do not show.
if(CMAKE_CXX_COMPILER_ID MATCHES "GNU|Clang")
    add_compile_options(-Wall -Wextra)
    if(NOT MINGW)   # breaks connections there (third_party/libtorrent/build.sh)
        add_compile_options(-ffunction-sections -fdata-sections)   # the link drops unused functions
    endif()
    if(CJ_WARNINGS_AS_ERRORS)
        add_compile_options(-Werror)
    endif()
    if(CJ_SANITIZE)
        add_compile_options(-fsanitize=address,undefined -fno-omit-frame-pointer -fno-sanitize-recover=undefined)
        add_link_options(-fsanitize=address,undefined)
    endif()
    if(CJ_SANITIZE_THREAD)
        add_compile_options(-fsanitize=thread -fno-omit-frame-pointer)
        add_link_options(-fsanitize=thread)
        # GCC warns that TSan does not model the fences in Boost.Asio's
        # headers; that is a limit of the tool, not a fault here.
        if(CMAKE_CXX_COMPILER_ID STREQUAL "GNU")
            add_compile_options(-Wno-tsan)
        endif()
    endif()
    if(CJ_FUZZ)
        if(NOT CMAKE_CXX_COMPILER_ID MATCHES "Clang")
            message(FATAL_ERROR "CJ_FUZZ needs clang (libFuzzer)")
        endif()
        add_compile_options(-fsanitize=fuzzer-no-link,address,undefined -fno-omit-frame-pointer
                            -fno-sanitize-recover=undefined)
        add_link_options(-fsanitize=address,undefined)
    endif()
endif()

add_subdirectory(src)

if(CJ_BUILD_TESTS)
    enable_testing()
    find_package(Qt6 REQUIRED COMPONENTS Test)
    add_subdirectory(tests)
endif()
if(CJ_FUZZ)
    add_subdirectory(tests/fuzz)
endif()
