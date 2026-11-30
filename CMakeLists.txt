cmake_minimum_required(VERSION 4.3)

project(nlp LANGUAGES CXX)

set(CMAKE_CXX_STANDARD 23)
set(CMAKE_CXX_STANDARD_REQUIRED ON)
set(CMAKE_CXX_EXTENSIONS OFF)

# find_package(pybind11 REQUIRED)
# find_package(utf8proc REQUIRED)
# find_package(OpenXLSX REQUIRED)
# find_package(GTest REQUIRED)

add_executable(nlp main/main.cpp)

# target_link_libraries(nlp pybind11_all_do_not_use)
# target_link_libraries(nlp utf8proc::utf8proc)
# target_link_libraries(nlp OpenXLSX::OpenXLSX)
# target_link_libraries(nlp gtest::gtest)