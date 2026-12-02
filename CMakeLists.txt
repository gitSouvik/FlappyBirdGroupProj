cmake_minimum_required(VERSION 3.16)
project(FlappyBird LANGUAGES CXX)

set(CMAKE_CXX_STANDARD 17)
set(CMAKE_CXX_STANDARD_REQUIRED ON)
set(CMAKE_AUTOMOC ON)
set(CMAKE_AUTORCC ON)

# Works with Qt 6 (recommended) or Qt 5 (5.15+)
find_package(QT NAMES Qt6 Qt5 REQUIRED COMPONENTS Widgets Network)
find_package(Qt${QT_VERSION_MAJOR} REQUIRED COMPONENTS Widgets Network)
# Audio is optional: without Qt Multimedia the game runs silent.
find_package(Qt${QT_VERSION_MAJOR} QUIET OPTIONAL_COMPONENTS Multimedia)

set(PROJECT_SOURCES
    src/main.cpp
    src/gamesettings.cpp src/gamesettings.h
    src/pixelfont.cpp    src/pixelfont.h
    src/sprites.cpp      src/sprites.h
    src/gem.cpp          src/gem.h
    src/stages.cpp       src/stages.h
    src/weather.cpp      src/weather.h
    src/audio.cpp        src/audio.h
    src/ui.cpp           src/ui.h
    src/lannetwork.cpp   src/lannetwork.h
    src/gamewidget.cpp   src/gamewidget.h
    src/gamewidget_screens.cpp
    src/gamewidget_lan.cpp
    resources.qrc
)

if(QT_VERSION_MAJOR GREATER_EQUAL 6)
    qt_add_executable(FlappyBird
        MANUAL_FINALIZATION
        ${PROJECT_SOURCES}
    )
else()
    add_executable(FlappyBird ${PROJECT_SOURCES})
endif()

target_link_libraries(FlappyBird PRIVATE
    Qt${QT_VERSION_MAJOR}::Widgets
    Qt${QT_VERSION_MAJOR}::Network
)

if(Qt${QT_VERSION_MAJOR}Multimedia_FOUND)
    message(STATUS "Qt Multimedia found - sound enabled")
    target_compile_definitions(FlappyBird PRIVATE HAVE_AUDIO)
    target_link_libraries(FlappyBird PRIVATE Qt${QT_VERSION_MAJOR}::Multimedia)
else()
    message(STATUS "Qt Multimedia NOT found - building without sound")
endif()

if(ANDROID)
    set_target_properties(FlappyBird PROPERTIES
        QT_ANDROID_PACKAGE_SOURCE_DIR "${CMAKE_CURRENT_SOURCE_DIR}/android"
        QT_ANDROID_PACKAGE_NAME "com.retroqt.flappybird"
    )
endif()

if(WIN32)
    set_target_properties(FlappyBird PROPERTIES WIN32_EXECUTABLE ON)
endif()

if(QT_VERSION_MAJOR GREATER_EQUAL 6)
    qt_finalize_executable(FlappyBird)
endif()
