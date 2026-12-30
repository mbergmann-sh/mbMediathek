QT += testlib
CONFIG += testcase no_testcase_installs
CONFIG -= app_bundle
TARGET = tst_app
include(../../src/app/app.pri)
RESOURCES += ../../resources/resources.qrc
DEFINES += TEST_DATA_DIR=\\\"$$PWD/../data\\\"
INCLUDEPATH += ..
HEADERS += ../httpserver.h
SOURCES += tst_app.cpp
