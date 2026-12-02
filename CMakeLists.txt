cmake_minimum_required(VERSION 4.3)

project(nlp LANGUAGES CXX)

set(CMAKE_CONFIGURATION_TYPES "Release" CACHE STRING "" FORCE)

set(CMAKE_CXX_STANDARD 23)
set(CMAKE_CXX_STANDARD_REQUIRED ON)
set(CMAKE_CXX_EXTENSIONS OFF)

find_package(pybind11 REQUIRED)
find_package(uni-algo REQUIRED)
find_package(OpenXLSX REQUIRED)
find_package(GTest REQUIRED)

if (MSVC)
    add_compile_options(/utf-8)
endif()

add_library(nlp_core STATIC 
    core/pymanager.cpp
    core/pymanager.hpp
    core/utils.cpp
    core/utils.hpp
)
target_include_directories(nlp_core PUBLIC ${CMAKE_CURRENT_SOURCE_DIR})
target_link_libraries(nlp_core
    PUBLIC
        uni-algo::uni-algo
        OpenXLSX::OpenXLSX
    PRIVATE
        pybind11::embed
)

add_library(nlp_modules STATIC
    modules/analyzer/analyzer.cpp
    modules/analyzer/analyzer.hpp
    modules/extractor/extractor.cpp
    modules/extractor/extractor.hpp
    modules/preprocessor/preprocessor.cpp
    modules/preprocessor/preprocessor.hpp
    modules/solver/solver.cpp
    modules/solver/solver.hpp
)
target_include_directories(nlp_modules PUBLIC ${CMAKE_CURRENT_SOURCE_DIR})
target_link_libraries(nlp_modules PRIVATE 
    nlp_core
)

target_compile_options(nlp_modules PRIVATE $<$<CXX_COMPILER_ID:MSVC>:/W4>)

add_executable(nlp main/main.cpp)
target_link_libraries(nlp PRIVATE
    nlp_core
    nlp_modules
    # gtest::gtest
)