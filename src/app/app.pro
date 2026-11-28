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
    savefilmdialog.h \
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
    savefilmdialog.cpp \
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

# Windows release build: create the installer right after linking
# (windeployqt + Qt Installer Framework -> install/Output/mbMediathek-<version>-win64-setup.exe).
# Skip with: qmake CONFIG+=no_installer
win32:CONFIG(release, debug|release):!no_installer {
    MBM_INSTALLER_PS1 = $$shell_path($$clean_path($$PWD/../../install/windows/build-installer.ps1))
    MBM_EXE = $$shell_path($$clean_path($$DESTDIR/$${TARGET}.exe))
    QMAKE_POST_LINK += powershell -NoProfile -ExecutionPolicy Bypass -File $$shell_quote($$MBM_INSTALLER_PS1) \
        -DeployOnly -QtDir $$shell_quote($$shell_path($$[QT_INSTALL_PREFIX])) -ExePath $$shell_quote($$MBM_EXE)
}
