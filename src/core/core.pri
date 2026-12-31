# Core (non-GUI) sources shared by the application and the tests.
# sql: only for importing the SQLite histories of MediathekView (Qt brings its own SQLite)
QT += core network concurrent sql
CONFIG += c++17
msvc: QMAKE_CXXFLAGS += /utf-8
INCLUDEPATH += $$PWD
# liblzma: bundled in 3rdparty/xz, nothing to install. CONFIG+=system_lzma links the
# system library instead (optionally with LZMA_DIR=<prefix with include/ and lib/>).
system_lzma {
    LIBS += -llzma
    !isEmpty(LZMA_DIR) {
        INCLUDEPATH += $$LZMA_DIR/include
        LIBS = -L$$LZMA_DIR/lib $$LIBS
    }
} else {
    include($$PWD/../../3rdparty/xz/xz.pri)
}

HEADERS += \
    $$PWD/film.h \
    $$PWD/xzdecoder.h \
    $$PWD/filmlistparser.h \
    $$PWD/filmstore.h \
    $$PWD/appsettings.h \
    $$PWD/filmlistloader.h \
    $$PWD/listcache.h

SOURCES += \
    $$PWD/film.cpp \
    $$PWD/xzdecoder.cpp \
    $$PWD/filmlistparser.cpp \
    $$PWD/filmstore.cpp \
    $$PWD/appsettings.cpp \
    $$PWD/filmlistloader.cpp \
    $$PWD/listcache.cpp

HEADERS += \
    $$PWD/jsonio.h \
    $$PWD/parallel.h \
    $$PWD/episodes.h \
    $$PWD/savedfilters.h \
    $$PWD/mvimport.h \
    $$PWD/onlinesearch.h \
    $$PWD/livetv.h \
    $$PWD/audiothek.h \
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
    $$PWD/episodes.cpp \
    $$PWD/savedfilters.cpp \
    $$PWD/mvimport.cpp \
    $$PWD/onlinesearch.cpp \
    $$PWD/livetv.cpp \
    $$PWD/audiothek.cpp \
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
