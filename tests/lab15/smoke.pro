QT += core gui widgets network testlib
CONFIG += c++17 testcase
CONFIG -= app_bundle
TEMPLATE = app
TARGET = lab15-smoke
INCLUDEPATH += ../..
SOURCES += smoke.cpp ../../applog.cpp ../../taskdelegate.cpp
