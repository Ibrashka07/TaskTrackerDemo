QT += core gui widgets concurrent

CONFIG += c++17
# На macOS console может мешать открытию окна, но для логов оставь как есть
# CONFIG += console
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
    edittaskdialog.cpp \
    taskimporter.cpp

HEADERS += \
    mainwindow.h \
    numericfilter.h \
    progresswidget.h \
    taskdelegate.h \
    widgets.h \
    loadingspinner.h \
    notificationwidget.h \
    edittaskdialog.h \
    taskimporter.h
SOURCES += taskstorage.cpp
HEADERS += taskstorage.h
SOURCES += filemanager.cpp
HEADERS += filemanager.h

QT += sql
SOURCES += taskdatabase.cpp
HEADERS += taskdatabase.h

QT += network
SOURCES += udpsync.cpp udpsyncprotocol.cpp
HEADERS += udpsync.h udpsyncprotocol.h
SOURCES += udpsyncwindow.cpp
HEADERS += udpsyncwindow.h

QT += network
SOURCES += weatherdata.cpp weatherclient.cpp
HEADERS += weatherdata.h weatherclient.h
SOURCES += trackerweather.cpp
HEADERS += trackerweather.h

SOURCES += taskexchange.cpp
HEADERS += taskexchange.h

SOURCES += applog.cpp
HEADERS += applog.h
HEADERS += inputvalidation.h
