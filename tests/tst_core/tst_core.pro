QT += testlib network
QT -= gui
CONFIG += console testcase no_testcase_installs
CONFIG -= app_bundle
TARGET = tst_core
include(../../src/core/core.pri)
DEFINES += TEST_DATA_DIR=\\\"$$PWD/../data\\\"
SOURCES += tst_core.cpp
