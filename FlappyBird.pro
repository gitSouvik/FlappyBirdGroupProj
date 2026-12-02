QT += core gui widgets network
CONFIG += c++17
TARGET = FlappyBird
TEMPLATE = app

# Optional sound (Qt Multimedia)
qtHaveModule(multimedia) {
    QT += multimedia
    DEFINES += HAVE_AUDIO
}

RESOURCES += resources.qrc

android {
    ANDROID_PACKAGE_SOURCE_DIR = $$PWD/android
}

SOURCES += \
    src/main.cpp \
    src/gamesettings.cpp \
    src/pixelfont.cpp \
    src/sprites.cpp \
    src/gem.cpp \
    src/stages.cpp \
    src/weather.cpp \
    src/audio.cpp \
    src/ui.cpp \
    src/lannetwork.cpp \
    src/gamewidget.cpp \
    src/gamewidget_screens.cpp \
    src/gamewidget_lan.cpp

HEADERS += \
    src/gamesettings.h \
    src/pixelfont.h \
    src/sprites.h \
    src/gem.h \
    src/stages.h \
    src/weather.h \
    src/audio.h \
    src/ui.h \
    src/lannetwork.h \
    src/gamewidget.h
