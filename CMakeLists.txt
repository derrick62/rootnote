cmake_minimum_required(VERSION 3.19)
project(Rootnote VERSION 0.2.0 LANGUAGES CXX)

set(CMAKE_CXX_STANDARD 17)
set(CMAKE_CXX_STANDARD_REQUIRED ON)
set(CMAKE_AUTOMOC ON)

find_package(Qt6 REQUIRED COMPONENTS Widgets Multimedia Sql Network Test)
if(UNIX AND NOT APPLE)
    find_package(Qt6 REQUIRED COMPONENTS DBus)
endif()
find_package(PkgConfig REQUIRED)
pkg_check_modules(TAGLIB REQUIRED IMPORTED_TARGET taglib)
pkg_check_modules(GSTREAMER REQUIRED IMPORTED_TARGET gstreamer-1.0)

set(ROOTNOTE_PLATFORM_SOURCES
    src/platform/scrobbler.cpp)
if(UNIX AND NOT APPLE)
    list(APPEND ROOTNOTE_PLATFORM_SOURCES
        src/platform/mpris.h
        src/platform/mpris.cpp)
elseif(WIN32)
    list(APPEND ROOTNOTE_PLATFORM_SOURCES
        src/platform/media_keys_win.h
        src/platform/media_keys_win.cpp)
endif()

add_library(rootnote_core STATIC
    src/library/lyrics.cpp
    src/library/music_library.cpp
    src/playback/playback_controller.cpp
    ${ROOTNOTE_PLATFORM_SOURCES}
    src/ui/convert_dialog.cpp
    src/ui/equalizer_dialog.cpp
    src/ui/lyrics_view.cpp
    src/ui/scrobble_dialog.cpp
    src/ui/settings_dialog.cpp
    src/ui/smart_playlist_dialog.cpp
    src/ui/tag_editor_dialog.cpp
    src/ui/track_banner.cpp
    src/ui/track_view.cpp
    src/ui/main_window.cpp
    src/ui/main_window_build.cpp
    src/ui/main_window_appearance.cpp
    src/ui/main_window_browse.cpp
    src/ui/main_window_player.cpp
    src/ui/main_window_session.cpp
    src/ui/main_window_actions.cpp)
target_include_directories(rootnote_core PUBLIC src)
target_compile_definitions(rootnote_core PRIVATE ROOTNOTE_VERSION="${PROJECT_VERSION}")
target_link_libraries(rootnote_core PUBLIC Qt6::Widgets Qt6::Multimedia Qt6::Sql Qt6::Network PkgConfig::TAGLIB PkgConfig::GSTREAMER)
if(UNIX AND NOT APPLE)
    target_compile_definitions(rootnote_core PUBLIC ROOTNOTE_HAS_MPRIS)
    target_link_libraries(rootnote_core PUBLIC Qt6::DBus)
elseif(WIN32)
    target_compile_definitions(rootnote_core PUBLIC ROOTNOTE_HAS_WIN_MEDIA_KEYS)
endif()

if(WIN32)
    add_executable(rootnote WIN32 src/main.cpp packaging/windows/rootnote.rc)
else()
    add_executable(rootnote src/main.cpp)
endif()
target_link_libraries(rootnote PRIVATE rootnote_core)

enable_testing()
add_executable(rootnote_tests tests/test_core.cpp)
target_link_libraries(rootnote_tests PRIVATE rootnote_core Qt6::Test)
add_test(NAME core COMMAND rootnote_tests)
set_tests_properties(core PROPERTIES ENVIRONMENT "QT_QPA_PLATFORM=offscreen")

include(GNUInstallDirs)
install(TARGETS rootnote RUNTIME DESTINATION ${CMAKE_INSTALL_BINDIR})
if(UNIX AND NOT APPLE)
    install(FILES packaging/rootnote.desktop DESTINATION ${CMAKE_INSTALL_DATADIR}/applications)
    install(FILES packaging/rootnote.svg DESTINATION ${CMAKE_INSTALL_DATADIR}/icons/hicolor/scalable/apps)
endif()
