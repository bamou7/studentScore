cmake_minimum_required(VERSION 3.19)
project(studentpage_tests LANGUAGES CXX)

set(CMAKE_CXX_STANDARD 17)
set(CMAKE_CXX_STANDARD_REQUIRED ON)
set(CMAKE_CXX_EXTENSIONS OFF)
set(CMAKE_AUTOMOC ON)

find_package(Qt6 6.5 REQUIRED COMPONENTS Core Widgets Test)
qt_standard_project_setup()

set(PROJECT_ROOT "${CMAKE_CURRENT_SOURCE_DIR}/../..")

set(QT_VERSION_MAJOR 6)
set(QT_NO_PRIVATE_MODULE_WARNING ON)
add_subdirectory("${PROJECT_ROOT}/third_party/QXlsx"
                 "${CMAKE_CURRENT_BINARY_DIR}/QXlsx")

add_executable(tst_studentpage
    tst_studentpage.cpp
    ../studentpage.cpp
    ../studentpage.h
    ../../common/src/datastore.cpp
    ../../common/include/datastore.h
)

target_include_directories(tst_studentpage PRIVATE
    "${CMAKE_CURRENT_SOURCE_DIR}/.."
    "${CMAKE_CURRENT_SOURCE_DIR}/../../common/include"
)

target_link_libraries(tst_studentpage PRIVATE
    QXlsx::QXlsx
    Qt6::Core
    Qt6::Widgets
    Qt6::Test
)
target_compile_features(tst_studentpage PRIVATE cxx_std_17)

enable_testing()
add_test(NAME student_page_tests COMMAND tst_studentpage)
