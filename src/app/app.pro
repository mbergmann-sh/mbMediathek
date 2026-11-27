TEMPLATE = app
TARGET = mbMediathek
QT += widgets
CONFIG += c++17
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
    mainwindow.cpp

unix:!macx {
    target.path = /usr/local/bin
    INSTALLS += target
}
