cmake_minimum_required(VERSION 3.19)
project(course_page_tests LANGUAGES CXX)

set(CMAKE_CXX_STANDARD 17)
set(CMAKE_CXX_STANDARD_REQUIRED ON)
set(CMAKE_CXX_EXTENSIONS OFF)

find_package(Qt6 6.5 REQUIRED COMPONENTS Core Widgets Test)
qt_standard_project_setup()

set(PROJECT_ROOT "${CMAKE_CURRENT_SOURCE_DIR}/../..")

add_executable(test_coursepage
    test_coursepage.cpp
    "${PROJECT_ROOT}/course/coursepage.cpp"
    "${PROJECT_ROOT}/course/coursepage.h"
    "${PROJECT_ROOT}/common/src/datastore.cpp"
    "${PROJECT_ROOT}/common/include/datastore.h"
)

target_include_directories(test_coursepage PRIVATE
    "${PROJECT_ROOT}/course"
    "${PROJECT_ROOT}/common/include"
)

target_link_libraries(test_coursepage PRIVATE
    Qt6::Core
    Qt6::Widgets
    Qt6::Test
)
target_compile_features(test_coursepage PRIVATE cxx_std_17)

enable_testing()
add_test(NAME course_page_tests COMMAND test_coursepage)
