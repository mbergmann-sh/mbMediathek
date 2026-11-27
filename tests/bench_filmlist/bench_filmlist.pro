# Command line benchmark: bench_filmlist <Filmliste.xz> [Suchtext]
QT -= gui
CONFIG += console
CONFIG -= app_bundle
TARGET = bench_filmlist
include(../../src/core/core.pri)
SOURCES += main.cpp
