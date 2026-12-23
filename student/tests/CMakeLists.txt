cmake_minimum_required(VERSION 3.19)
project(studentpage_tests LANGUAGES CXX)

set(CMAKE_CXX_STANDARD 17)
set(CMAKE_CXX_STANDARD_REQUIRED ON)
set(CMAKE_CXX_EXTENSIONS OFF)
set(CMAKE_AUTOMOC ON)

find_package(Qt6 6.5 REQUIRED COMPONENTS Core Widgets Test)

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
    Qt6::Core
    Qt6::Widgets
    Qt6::Test
)
