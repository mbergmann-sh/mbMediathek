# Everything except main.cpp, also used by tests/tst_app
QT += widgets
INCLUDEPATH += $$PWD
include(../core/core.pri)

HEADERS += \
    $$PWD/appcontext.h \
    $$PWD/filmtablemodel.h \
    $$PWD/filmview.h \
    $$PWD/filmstab.h \
    $$PWD/hitcounter.h \
    $$PWD/importdialog.h \
    $$PWD/onlinetabs.h \
    $$PWD/abodialog.h \
    $$PWD/downloadstab.h \
    $$PWD/listtabs.h \
    $$PWD/settingsdialog.h \
    $$PWD/sendericons.h \
    $$PWD/themes.h \
    $$PWD/screenfit.h \
    $$PWD/windowstate.h \
    $$PWD/savefilmdialog.h \
    $$PWD/mainwindow.h

SOURCES += \
    $$PWD/appcontext.cpp \
    $$PWD/filmtablemodel.cpp \
    $$PWD/filmview.cpp \
    $$PWD/filmstab.cpp \
    $$PWD/hitcounter.cpp \
    $$PWD/importdialog.cpp \
    $$PWD/onlinetabs.cpp \
    $$PWD/abodialog.cpp \
    $$PWD/downloadstab.cpp \
    $$PWD/listtabs.cpp \
    $$PWD/settingsdialog.cpp \
    $$PWD/sendericons.cpp \
    $$PWD/themes.cpp \
    $$PWD/screenfit.cpp \
    $$PWD/windowstate.cpp \
    $$PWD/savefilmdialog.cpp \
    $$PWD/mainwindow.cpp
