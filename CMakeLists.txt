cmake_minimum_required(VERSION 3.19)
project(Rootnote VERSION 0.1.4 LANGUAGES CXX)

set(CMAKE_CXX_STANDARD 17)
set(CMAKE_CXX_STANDARD_REQUIRED ON)
set(CMAKE_AUTOMOC ON)

find_package(Qt6 REQUIRED COMPONENTS Widgets Multimedia Sql Network DBus Test)
find_package(PkgConfig REQUIRED)
pkg_check_modules(TAGLIB REQUIRED IMPORTED_TARGET taglib)

add_library(rootnote_core STATIC
    src/library/music_library.cpp
    src/playback/playback_controller.cpp
    src/ui/track_view.cpp
    src/ui/main_window.cpp
    src/platform/mpris.h
    src/platform/mpris.cpp)
target_include_directories(rootnote_core PUBLIC src)
target_link_libraries(rootnote_core PUBLIC Qt6::Widgets Qt6::Multimedia Qt6::Sql Qt6::Network Qt6::DBus PkgConfig::TAGLIB)

add_executable(rootnote src/main.cpp)
target_link_libraries(rootnote PRIVATE rootnote_core)

enable_testing()
add_executable(rootnote_tests tests/test_core.cpp)
target_link_libraries(rootnote_tests PRIVATE rootnote_core Qt6::Test)
add_test(NAME core COMMAND rootnote_tests)
set_tests_properties(core PROPERTIES ENVIRONMENT "QT_QPA_PLATFORM=offscreen")

include(GNUInstallDirs)
install(TARGETS rootnote RUNTIME DESTINATION ${CMAKE_INSTALL_BINDIR})
install(FILES packaging/rootnote.desktop DESTINATION ${CMAKE_INSTALL_DATADIR}/applications)
install(FILES packaging/rootnote.svg DESTINATION ${CMAKE_INSTALL_DATADIR}/icons/hicolor/scalable/apps)
