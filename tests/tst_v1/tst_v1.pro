QT += testlib network sql
QT -= gui
CONFIG += console testcase no_testcase_installs
CONFIG -= app_bundle
TARGET = tst_v1
include(../../src/core/core.pri)
DEFINES += TEST_DATA_DIR=\\\"$$PWD/../data\\\"
INCLUDEPATH += ..
HEADERS += ../httpserver.h tst_v1.h
SOURCES += tst_v1.cpp
