cmake_minimum_required(VERSION 3.21)

project(TaskTrackerDemo VERSION 1.0.0 LANGUAGES CXX)

find_package(Qt6 6.2 REQUIRED COMPONENTS Core Gui Widgets Concurrent Sql Network)

set(CMAKE_AUTOMOC ON)
set(CMAKE_AUTOUIC ON)
set(CMAKE_AUTORCC ON)
set(CMAKE_CXX_EXTENSIONS OFF)

qt_add_executable(TaskTrackerDemo
    main.cpp
    applog.cpp applog.h inputvalidation.h
    mainwindow.cpp mainwindow.h
    numericfilter.cpp numericfilter.h
    progresswidget.cpp progresswidget.h
    taskdelegate.cpp taskdelegate.h
    widgets.h
    loadingspinner.cpp loadingspinner.h
    notificationwidget.cpp notificationwidget.h
    edittaskdialog.cpp edittaskdialog.h
    taskimporter.cpp taskimporter.h
    taskstorage.cpp taskstorage.h
    filemanager.cpp filemanager.h
    taskdatabase.cpp taskdatabase.h
    udpsync.cpp udpsync.h
    udpsyncprotocol.cpp udpsyncprotocol.h
    udpsyncwindow.cpp udpsyncwindow.h
    weatherdata.cpp weatherdata.h
    weatherclient.cpp weatherclient.h
    trackerweather.cpp trackerweather.h
    taskexchange.cpp taskexchange.h
)

target_compile_features(TaskTrackerDemo PRIVATE cxx_std_17)
target_link_libraries(TaskTrackerDemo PRIVATE
    Qt6::Core Qt6::Gui Qt6::Widgets Qt6::Concurrent Qt6::Sql Qt6::Network
)
if(MSVC)
    target_compile_options(TaskTrackerDemo PRIVATE /utf-8)
endif()
set_target_properties(TaskTrackerDemo PROPERTIES WIN32_EXECUTABLE TRUE)

# A deploy tool adds shared libraries and plugins to this staged executable.
if(WIN32)
    install(TARGETS TaskTrackerDemo RUNTIME DESTINATION .)
else()
    install(TARGETS TaskTrackerDemo RUNTIME DESTINATION bin)
endif()
