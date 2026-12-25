cmake_minimum_required(VERSION 3.19)
project(session_access_tests LANGUAGES CXX)

set(CMAKE_CXX_STANDARD 17)
set(CMAKE_CXX_STANDARD_REQUIRED ON)
set(CMAKE_CXX_EXTENSIONS OFF)
set(CMAKE_AUTOMOC ON)

find_package(Qt6 6.5 REQUIRED COMPONENTS Core Widgets Network Test)

set(PROJECT_ROOT "${CMAKE_CURRENT_SOURCE_DIR}/../..")

set(QT_VERSION_MAJOR 6)
set(QT_NO_PRIVATE_MODULE_WARNING ON)
add_subdirectory("${PROJECT_ROOT}/third_party/QXlsx"
                 "${CMAKE_CURRENT_BINARY_DIR}/QXlsx")

add_executable(tst_session_access
    tst_session_access.cpp
    ../mainwindow.cpp
    ../mainwindow.h
    ../dataexcel.cpp
    ../dataexcel.h
    ../appinfo.h
    ../helpcontent.cpp
    ../helpcontent.h
    ../updatechecker.cpp
    ../updatechecker.h
    ../roleselectdialog.cpp
    ../roleselectdialog.h
    "${PROJECT_ROOT}/common/src/datastore.cpp"
    "${PROJECT_ROOT}/common/include/datastore.h"
    "${PROJECT_ROOT}/common/include/user_session.h"
    "${PROJECT_ROOT}/common/include/permissions.h"
    "${PROJECT_ROOT}/student/studentpage.cpp"
    "${PROJECT_ROOT}/student/studentpage.h"
    "${PROJECT_ROOT}/course/coursepage.cpp"
    "${PROJECT_ROOT}/course/coursepage.h"
    "${PROJECT_ROOT}/score/scorepage.cpp"
    "${PROJECT_ROOT}/score/scorepage.h"
    "${PROJECT_ROOT}/query/querypage.cpp"
    "${PROJECT_ROOT}/query/querypage.h"
    "${PROJECT_ROOT}/warning/warningcalculator.cpp"
    "${PROJECT_ROOT}/warning/warningcalculator.h"
    "${PROJECT_ROOT}/warning/warningpage.cpp"
    "${PROJECT_ROOT}/warning/warningpage.h"
)

target_include_directories(tst_session_access PRIVATE
    "${PROJECT_ROOT}/common/include"
    "${PROJECT_ROOT}/app"
    "${PROJECT_ROOT}/student"
    "${PROJECT_ROOT}/course"
    "${PROJECT_ROOT}/score"
    "${PROJECT_ROOT}/query"
    "${PROJECT_ROOT}/warning"
)

target_link_libraries(tst_session_access PRIVATE
    QXlsx::QXlsx
    Qt6::Core
    Qt6::Widgets
    Qt6::Network
    Qt6::Test
)
