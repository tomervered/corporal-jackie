function(cj_add_test name)
    qt_add_executable(${name} ${name}.cpp ${ARGN})
    target_link_libraries(${name} PRIVATE cj_common Qt6::Test)
    target_include_directories(${name} PRIVATE ${CMAKE_CURRENT_SOURCE_DIR})
    # A log file as well as the console: on Windows CI a test that hangs
    # and is aborted loses its console output; the file keeps it.
    add_test(NAME ${name} COMMAND ${name} -o ${CMAKE_CURRENT_BINARY_DIR}/${name}.log,txt -o -,txt)
endfunction()

cj_add_test(tst_common)

# Every text of the app in each of its languages.
cj_add_test(tst_languages)
target_link_libraries(tst_languages PRIVATE cj_app)
target_compile_definitions(tst_languages PRIVATE CJ_SOURCE_DIR="${PROJECT_SOURCE_DIR}")

# Session against the fake target: no mpv needed.
cj_add_test(tst_session FakeTarget.h)
target_link_libraries(tst_session PRIVATE cj_session)

# The real mpv target, headless, on a bundled clip.
cj_add_test(tst_mpvtarget FakeHttpServer.h)
target_link_libraries(tst_mpvtarget PRIVATE cj_targets cj::mpv Qt6::Network)
target_compile_definitions(tst_mpvtarget PRIVATE CJ_TEST_DATA_DIR="${CMAKE_CURRENT_SOURCE_DIR}/data")

# The torrent stream broker against a local swarm.
cj_add_test(tst_broker TorrentHarness.h FakeHttpServer.h)
target_link_libraries(tst_broker PRIVATE cj_broker cj::libtorrent Qt6::Network)
if(WIN32)
    target_compile_definitions(tst_broker PRIVATE WIN32_LEAN_AND_MEAN NOMINMAX)
endif()
set_tests_properties(tst_broker PROPERTIES TIMEOUT 300)

# Magnet links played end to end: Session, mpv, the torrent:// protocol and
# the broker, against local seeders.
cj_add_test(tst_torrentstream TorrentHarness.h)
target_link_libraries(tst_torrentstream PRIVATE cj_targets cj_transports cj_broker cj::libtorrent)
target_compile_definitions(tst_torrentstream PRIVATE CJ_TEST_DATA_DIR="${CMAKE_CURRENT_SOURCE_DIR}/data")
if(WIN32)
    target_compile_definitions(tst_torrentstream PRIVATE WIN32_LEAN_AND_MEAN NOMINMAX)
endif()
set_tests_properties(tst_torrentstream PROPERTIES TIMEOUT 300)

# Source adapters and the browse model, against a fake add-on server.
cj_add_test(tst_sources FakeHttpServer.h FakeTarget.h)
target_link_libraries(tst_sources PRIVATE cj_sources)

# Things picked in the browse model play in mpv: add-on web and torrent
# streams, and a local file with its subtitle.
cj_add_test(tst_browseplay FakeHttpServer.h TorrentHarness.h)
target_link_libraries(tst_browseplay PRIVATE cj_sources cj_targets cj_transports cj_broker cj::libtorrent)
target_compile_definitions(tst_browseplay PRIVATE CJ_TEST_DATA_DIR="${CMAKE_CURRENT_SOURCE_DIR}/data")
if(WIN32)
    target_compile_definitions(tst_browseplay PRIVATE WIN32_LEAN_AND_MEAN NOMINMAX)
endif()
set_tests_properties(tst_browseplay PROPERTIES TIMEOUT 300)

# The database: migrations, persistence, history, library, export/import;
# and the Library against the fake target.
cj_add_test(tst_storage FakeTarget.h)
target_link_libraries(tst_storage PRIVATE cj_storage cj::sqlite)

# The app's core as main() builds it, against the fake target: settings kept
# between runs, defaults, import, old settings; preferences and caches.
cj_add_test(tst_app FakeTarget.h)
target_link_libraries(tst_app PRIVATE cj_app)

# Gamepads through SDL3 itself, with a pretend pad.
if(TARGET SDL3::SDL3)
    cj_add_test(tst_gamepad)
    target_link_libraries(tst_gamepad PRIVATE cj_app SDL3::SDL3)
endif()

# Downloads to a chosen folder: torrents (in order, and the normal way) from
# local seeders, web links from a fake server.
cj_add_test(tst_downloads TorrentHarness.h FakeHttpServer.h)
target_link_libraries(tst_downloads PRIVATE cj_app cj_broker cj::libtorrent Qt6::Network)
if(WIN32)
    target_compile_definitions(tst_downloads PRIVATE WIN32_LEAN_AND_MEAN NOMINMAX)
endif()
set_tests_properties(tst_downloads PROPERTIES TIMEOUT 300)

# The window, loaded as the app loads it, against the fake target and a fake
# add-on: every page opens, keys work, and QML gives no warnings.
include(${PROJECT_SOURCE_DIR}/src/ui/QmlFiles.cmake)
find_package(Qt6 REQUIRED COMPONENTS Quick)
cj_add_test(tst_ui FakeHttpServer.h FakeTarget.h)
target_link_libraries(tst_ui PRIVATE cj_app Qt6::Gui Qt6::Quick)
cj_add_ui_module(tst_ui)

# Pictures of the window for docs and pull requests (not a test; ctest does
# not run it). See gallery/ui_gallery.cpp for how to run it.
add_subdirectory(gallery)

# Benchmark: the player (bench_player) in its own process against a local
# seeder, on disk and in RAM. Labelled "bench": CI runs it in a step of its
# own and prints the numbers (ctest -L bench -V); plain ctest -LE bench skips it.
qt_add_executable(bench_player bench/bench_player.cpp)
target_link_libraries(bench_player PRIVATE cj_broker)
if(WIN32)
    target_link_libraries(bench_player PRIVATE psapi)
endif()
cj_add_test(tst_bench TorrentHarness.h)
target_link_libraries(tst_bench PRIVATE cj::libtorrent)
target_compile_definitions(tst_bench PRIVATE CJ_BENCH_PLAYER="$<TARGET_FILE:bench_player>")
if(WIN32)
    target_compile_definitions(tst_bench PRIVATE WIN32_LEAN_AND_MEAN NOMINMAX)
endif()
add_dependencies(tst_bench bench_player)
set_tests_properties(tst_bench PROPERTIES TIMEOUT 600 LABELS bench)
# The mpv side of the benchmark: time to the first frame and seconds stalled
# while a magnet plays (also run, unlabelled, inside tst_torrentstream).
add_test(NAME bench_mpv COMMAND tst_torrentstream magnetPlaysToTheEnd)
set_tests_properties(bench_mpv PROPERTIES TIMEOUT 300 LABELS bench)

# Decoding benchmark (libmpv headless, software decoding of the bundled clip):
# frames per second, CPU time, peak memory and seek time. Compare an old and a
# new mpv/FFmpeg build with bench/compare_decode.py. ctest -L bench -V.
add_executable(bench_decode bench/bench_decode.cpp)
target_link_libraries(bench_decode PRIVATE cj::mpv)
if(WIN32)
    target_link_libraries(bench_decode PRIVATE psapi)
endif()
# 1080p clips (H.264, HEVC 10-bit, AV1), 6 s of a synthetic test pattern each.
foreach(clip h264-1080p hevc10-1080p av1-1080p)
    add_test(NAME bench_decode_${clip} COMMAND bench_decode ${CMAKE_CURRENT_SOURCE_DIR}/data/bench/${clip}.mkv)
    set_tests_properties(bench_decode_${clip} PROPERTIES TIMEOUT 600 LABELS bench)
endforeach()

# Download benchmark: a whole file with each download mode and with other
# clients (aria2, Transmission, qBittorrent, WebTorrent) through
# bench/download_competitor.cjs. Its own label, so the weekly "bench" runs
# skip it: ctest -L download-bench -V.
cj_add_test(tst_benchdownload TorrentHarness.h)
target_link_libraries(tst_benchdownload PRIVATE cj_app cj_broker cj::libtorrent Qt6::Network)
target_compile_definitions(tst_benchdownload PRIVATE CJ_BENCH_DIR="${CMAKE_CURRENT_SOURCE_DIR}/bench")
if(WIN32)
    target_compile_definitions(tst_benchdownload PRIVATE WIN32_LEAN_AND_MEAN NOMINMAX)
endif()
set_tests_properties(tst_benchdownload PROPERTIES TIMEOUT 3600 LABELS download-bench)

# A diagnostic, not a test: Boost.Asio's Windows timers (see ci.yml).
if(WIN32)
    add_executable(asio_timer_probe diag/asio_timer_probe.cpp)
    target_link_libraries(asio_timer_probe PRIVATE cj::libtorrent)
    target_compile_definitions(asio_timer_probe PRIVATE WIN32_LEAN_AND_MEAN NOMINMAX)
endif()
# Also built on Linux, so the probe itself can be checked there.
add_executable(session_churn_probe diag/session_churn_probe.cpp)
target_link_libraries(session_churn_probe PRIVATE cj::libtorrent)
if(WIN32)
    target_compile_definitions(session_churn_probe PRIVATE WIN32_LEAN_AND_MEAN NOMINMAX)
endif()
# Seeder and client on 127.0.0.1, round after round, logging every alert of
# a round that gets no metadata (see diag/loopback_probe.cpp).
add_executable(loopback_probe diag/loopback_probe.cpp)
target_link_libraries(loopback_probe PRIVATE cj::libtorrent)
if(WIN32)
    target_compile_definitions(loopback_probe PRIVATE WIN32_LEAN_AND_MEAN NOMINMAX)
endif()

# Archives and Usenet (src/packed): RAR/ZIP/TAR readers, yEnc, NZB, a fake
# news server, web volumes, and a RAR played in mpv.
cj_add_test(tst_cast)
target_link_libraries(tst_cast PRIVATE cj_cast cj_session Qt6::Network)

cj_add_test(tst_packed ArchiveWriters.h FakeHttpServer.h)
target_link_libraries(tst_packed PRIVATE cj_packed cj_sources cj_targets cj::mpv Qt6::Network)
target_compile_definitions(tst_packed PRIVATE CJ_TEST_DATA_DIR="${CMAKE_CURRENT_SOURCE_DIR}/data")
find_package(ZLIB QUIET)
if(ZLIB_FOUND)
    target_link_libraries(tst_packed PRIVATE ZLIB::ZLIB)
    target_compile_definitions(tst_packed PRIVATE CJ_HAVE_ZLIB)
endif()
