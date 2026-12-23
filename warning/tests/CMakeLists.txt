cmake_minimum_required(VERSION 3.19)
project(warning_tests LANGUAGES CXX)

set(CMAKE_CXX_STANDARD 17)
set(CMAKE_CXX_STANDARD_REQUIRED ON)
set(CMAKE_CXX_EXTENSIONS OFF)
set(CMAKE_AUTOMOC ON)

find_package(Qt6 6.5 REQUIRED COMPONENTS Core Widgets Test)
qt_standard_project_setup()

add_executable(warning_tests
    warning_tests.cpp
    ${CMAKE_CURRENT_SOURCE_DIR}/../warningcalculator.cpp
    ${CMAKE_CURRENT_SOURCE_DIR}/../warningcalculator.h
    ${CMAKE_CURRENT_SOURCE_DIR}/../warningpage.cpp
    ${CMAKE_CURRENT_SOURCE_DIR}/../warningpage.h
    ${CMAKE_CURRENT_SOURCE_DIR}/../../common/src/datastore.cpp
    ${CMAKE_CURRENT_SOURCE_DIR}/../../common/include/datastore.h
)

target_include_directories(warning_tests PRIVATE
    ${CMAKE_CURRENT_SOURCE_DIR}
    ${CMAKE_CURRENT_SOURCE_DIR}/..
    ${CMAKE_CURRENT_SOURCE_DIR}/../../common/include
)

target_link_libraries(warning_tests PRIVATE
    Qt6::Core
    Qt6::Widgets
    Qt6::Test
)

target_compile_features(warning_tests PRIVATE cxx_std_17)
