cmake_minimum_required(VERSION 3.19)
project(datastore_import_tests LANGUAGES CXX)

set(CMAKE_CXX_STANDARD 17)
set(CMAKE_CXX_STANDARD_REQUIRED ON)
set(CMAKE_CXX_EXTENSIONS OFF)
set(CMAKE_AUTOMOC ON)

find_package(Qt6 6.5 REQUIRED COMPONENTS Core Test)

set(PROJECT_ROOT "${CMAKE_CURRENT_SOURCE_DIR}/../..")

add_executable(tst_datastore_import
    tst_datastore_import.cpp
    "${PROJECT_ROOT}/common/src/datastore.cpp"
    "${PROJECT_ROOT}/common/include/datastore.h"
)

target_include_directories(tst_datastore_import PRIVATE
    "${PROJECT_ROOT}/common/include"
)

target_link_libraries(tst_datastore_import PRIVATE
    Qt6::Core
    Qt6::Test
)
