cmake_minimum_required(VERSION 3.19)
project(studentScore LANGUAGES CXX)

set(CMAKE_CXX_STANDARD 17)
set(CMAKE_CXX_STANDARD_REQUIRED ON)
set(CMAKE_CXX_EXTENSIONS OFF)

find_package(Qt6 6.5 REQUIRED COMPONENTS Core Widgets Network)
qt_standard_project_setup()

# QXlsx（MIT，源码随工程放在 third_party/QXlsx）用于导出真正的 .xlsx。
# 上游 CMake 文档：add_subdirectory 后链接 QXlsx::QXlsx。
set(QT_VERSION_MAJOR 6)
set(QT_NO_PRIVATE_MODULE_WARNING ON)
add_subdirectory("${CMAKE_CURRENT_SOURCE_DIR}/third_party/QXlsx")

# 公共数据层：只依赖 Qt Core。
file(GLOB GRADE_CORE_SOURCES CONFIGURE_DEPENDS
    "${CMAKE_CURRENT_SOURCE_DIR}/common/src/*.cpp"
)
file(GLOB GRADE_CORE_HEADERS CONFIGURE_DEPENDS
    "${CMAKE_CURRENT_SOURCE_DIR}/common/include/*.h"
)

add_library(grade_core STATIC ${GRADE_CORE_SOURCES} ${GRADE_CORE_HEADERS})
target_include_directories(grade_core PUBLIC
    "${CMAKE_CURRENT_SOURCE_DIR}/common/include"
)
target_link_libraries(grade_core PUBLIC Qt6::Core)
target_compile_features(grade_core PUBLIC cxx_std_17)

# 五个页面：自动收集各自目录顶层的 .cpp/.h，页面会话新增文件不需要改根 CMake。
file(GLOB PAGE_SOURCES CONFIGURE_DEPENDS
    "${CMAKE_CURRENT_SOURCE_DIR}/student/*.cpp"
    "${CMAKE_CURRENT_SOURCE_DIR}/course/*.cpp"
    "${CMAKE_CURRENT_SOURCE_DIR}/score/*.cpp"
    "${CMAKE_CURRENT_SOURCE_DIR}/query/*.cpp"
    "${CMAKE_CURRENT_SOURCE_DIR}/warning/*.cpp"
)
file(GLOB PAGE_HEADERS CONFIGURE_DEPENDS
    "${CMAKE_CURRENT_SOURCE_DIR}/student/*.h"
    "${CMAKE_CURRENT_SOURCE_DIR}/course/*.h"
    "${CMAKE_CURRENT_SOURCE_DIR}/score/*.h"
    "${CMAKE_CURRENT_SOURCE_DIR}/query/*.h"
    "${CMAKE_CURRENT_SOURCE_DIR}/warning/*.h"
)

qt_add_executable(studentScore
    WIN32
    "${CMAKE_CURRENT_SOURCE_DIR}/app/resources/app.rc"
    "${CMAKE_CURRENT_SOURCE_DIR}/app/main.cpp"
    "${CMAKE_CURRENT_SOURCE_DIR}/app/mainwindow.cpp"
    "${CMAKE_CURRENT_SOURCE_DIR}/app/mainwindow.h"
    "${CMAKE_CURRENT_SOURCE_DIR}/app/dataexcel.cpp"
    "${CMAKE_CURRENT_SOURCE_DIR}/app/dataexcel.h"
    "${CMAKE_CURRENT_SOURCE_DIR}/app/appinfo.h"
    "${CMAKE_CURRENT_SOURCE_DIR}/app/helpcontent.cpp"
    "${CMAKE_CURRENT_SOURCE_DIR}/app/helpcontent.h"
    "${CMAKE_CURRENT_SOURCE_DIR}/app/updatechecker.cpp"
    "${CMAKE_CURRENT_SOURCE_DIR}/app/updatechecker.h"
    "${CMAKE_CURRENT_SOURCE_DIR}/app/roleselectdialog.cpp"
    "${CMAKE_CURRENT_SOURCE_DIR}/app/roleselectdialog.h"
    ${PAGE_SOURCES}
    ${PAGE_HEADERS}
)

target_include_directories(studentScore PRIVATE
    "${CMAKE_CURRENT_SOURCE_DIR}/app"
    "${CMAKE_CURRENT_SOURCE_DIR}/student"
    "${CMAKE_CURRENT_SOURCE_DIR}/course"
    "${CMAKE_CURRENT_SOURCE_DIR}/score"
    "${CMAKE_CURRENT_SOURCE_DIR}/query"
    "${CMAKE_CURRENT_SOURCE_DIR}/warning"
)

target_link_libraries(studentScore PRIVATE
    grade_core
    QXlsx::QXlsx
    Qt6::Core
    Qt6::Widgets
    Qt6::Network
)
target_compile_features(studentScore PRIVATE cxx_std_17)

# Application icon embedded for QIcon(":/icons/app.ico").
qt_add_resources(studentScore "app_resources"
    PREFIX "/icons"
    BASE "${CMAKE_CURRENT_SOURCE_DIR}/app/resources"
    FILES "${CMAKE_CURRENT_SOURCE_DIR}/app/resources/app.ico"
)
