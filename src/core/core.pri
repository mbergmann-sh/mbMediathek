# Core (non-GUI) sources shared by the application and the tests.
QT += core network concurrent
CONFIG += c++17
msvc: QMAKE_CXXFLAGS += /utf-8
INCLUDEPATH += $$PWD
LIBS += -llzma

# liblzma outside the default search paths (e.g. Windows/vcpkg):
#   qmake LZMA_DIR=C:/vcpkg/installed/x64-windows
!isEmpty(LZMA_DIR) {
    INCLUDEPATH += $$LZMA_DIR/include
    LIBS = -L$$LZMA_DIR/lib $$LIBS
}

HEADERS += \
    $$PWD/film.h \
    $$PWD/xzdecoder.h \
    $$PWD/filmlistparser.h \
    $$PWD/filmstore.h \
    $$PWD/appsettings.h \
    $$PWD/filmlistloader.h

SOURCES += \
    $$PWD/film.cpp \
    $$PWD/xzdecoder.cpp \
    $$PWD/filmlistparser.cpp \
    $$PWD/filmstore.cpp \
    $$PWD/appsettings.cpp \
    $$PWD/filmlistloader.cpp

HEADERS += \
    $$PWD/jsonio.h \
    $$PWD/textmatcher.h \
    $$PWD/blacklist.h \
    $$PWD/abo.h \
    $$PWD/history.h \
    $$PWD/bookmarks.h \
    $$PWD/filmfilter.h \
    $$PWD/filenamebuilder.h \
    $$PWD/subtitles.h \
    $$PWD/programs.h \
    $$PWD/downloadmanager.h

SOURCES += \
    $$PWD/textmatcher.cpp \
    $$PWD/blacklist.cpp \
    $$PWD/abo.cpp \
    $$PWD/history.cpp \
    $$PWD/bookmarks.cpp \
    $$PWD/filmfilter.cpp \
    $$PWD/filenamebuilder.cpp \
    $$PWD/subtitles.cpp \
    $$PWD/programs.cpp \
    $$PWD/downloadmanager.cpp
