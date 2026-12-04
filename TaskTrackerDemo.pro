QT += core gui widgets

CONFIG += c++17
CONFIG -= app_bundle

TARGET = TaskTrackerDemo
TEMPLATE = app

SOURCES += \
    main.cpp \
    mainwindow.cpp \
    numericfilter.cpp \
    progresswidget.cpp \
    taskdelegate.cpp \
    loadingspinner.cpp \
    notificationwidget.cpp \
    edittaskdialog.cpp

HEADERS += \
    mainwindow.h \
    numericfilter.h \
    progresswidget.h \
    taskdelegate.h \
    widgets.h \
    loadingspinner.h \
    notificationwidget.h \
    edittaskdialog.h