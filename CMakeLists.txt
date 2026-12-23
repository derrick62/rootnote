cmake_minimum_required(VERSION 3.21)

project(rootnote VERSION 0.1.0 LANGUAGES CXX)

set(CMAKE_CXX_STANDARD 20)
set(CMAKE_CXX_STANDARD_REQUIRED ON)
set(CMAKE_CXX_EXTENSIONS OFF)
set(CMAKE_AUTOMOC ON)
set(CMAKE_AUTOUIC ON)
set(CMAKE_AUTORCC ON)

find_package(Qt6 REQUIRED COMPONENTS Core Gui Widgets Multimedia Sql)
find_package(PkgConfig REQUIRED)
pkg_check_modules(TAGLIB REQUIRED taglib)

add_executable(rootnote
    src/main.cpp
    src/app/application.cpp
    src/app/application.h
    src/ui/main_window.cpp
    src/ui/main_window.h
    src/playback/playback_controller.cpp
    src/playback/playback_controller.h
    src/library/music_library.cpp
    src/library/music_library.h
)

target_include_directories(rootnote PRIVATE src)
target_include_directories(rootnote PRIVATE ${TAGLIB_INCLUDE_DIRS})
target_link_libraries(rootnote PRIVATE Qt6::Core Qt6::Gui Qt6::Widgets Qt6::Multimedia Qt6::Sql ${TAGLIB_LIBRARIES})

if (MSVC)
    target_compile_options(rootnote PRIVATE /W4)
else()
    target_compile_options(rootnote PRIVATE -Wall -Wextra -Wpedantic)
endif()

install(TARGETS rootnote RUNTIME DESTINATION bin)
install(FILES packaging/rootnote.desktop DESTINATION share/applications)
