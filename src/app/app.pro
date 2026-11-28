TEMPLATE = app
TARGET = mbMediathek
QT += widgets
CONFIG += c++17 lrelease embed_translations
VERSION = 0.1.0
DEFINES += MBM_VERSION=\\\"$$VERSION\\\"

# UI translations (source language: English). Update with: lupdate src/app/app.pro
TRANSLATIONS = $$PWD/../../translations/mbmediathek_de.ts
QM_FILES_RESOURCE_PREFIX = /i18n
DESTDIR = $$OUT_PWD/../../bin

include(../core/core.pri)

HEADERS += \
    appcontext.h \
    filmtablemodel.h \
    filmstab.h \
    abodialog.h \
    downloadstab.h \
    listtabs.h \
    settingsdialog.h \
    sendericons.h \
    themes.h \
    screenfit.h \
    windowstate.h \
    mainwindow.h

SOURCES += \
    main.cpp \
    appcontext.cpp \
    filmtablemodel.cpp \
    filmstab.cpp \
    abodialog.cpp \
    downloadstab.cpp \
    listtabs.cpp \
    settingsdialog.cpp \
    sendericons.cpp \
    themes.cpp \
    screenfit.cpp \
    windowstate.cpp \
    mainwindow.cpp

RESOURCES += ../../resources/resources.qrc
win32: RC_ICONS = ../../resources/icons/mbmediathek.ico
win32: QMAKE_TARGET_DESCRIPTION = mbMediathek
win32: QMAKE_TARGET_PRODUCT = mbMediathek
win32: QMAKE_TARGET_COPYRIGHT = "(C) 2026 Michael Bergmann"
win32: QMAKE_TARGET_COMPANY = "Michael Bergmann"

# "make install" (used by install/debian/build-deb.sh with INSTALL_ROOT)
unix:!macx {
    isEmpty(PREFIX): PREFIX = /usr/local
    target.path = $$PREFIX/bin
    desktop.files = ../../install/linux/mbmediathek.desktop
    desktop.path = $$PREFIX/share/applications
    icon.files = ../../resources/icons/mbmediathek.svg
    icon.path = $$PREFIX/share/icons/hicolor/scalable/apps
    icon_png.files = ../../resources/icons/mbmediathek.png
    icon_png.path = $$PREFIX/share/icons/hicolor/256x256/apps
    INSTALLS += target desktop icon icon_png
}
