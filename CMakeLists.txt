cmake_minimum_required(VERSION 3.24)

project(CricketLegends
    VERSION 0.1.0
    DESCRIPTION "Cricket Legends - Engine-independent modular C++20 core (Phase 1)"
    LANGUAGES CXX
)

# Strict portable C++20 across MSVC (Win64), Clang (Android ARM64 / Linux), and GCC
set(CMAKE_CXX_STANDARD 20)
set(CMAKE_CXX_STANDARD_REQUIRED ON)
set(CMAKE_CXX_EXTENSIONS OFF)

# Export compile commands for VS Code IntelliSense
set(CMAKE_EXPORT_COMPILE_COMMANDS ON)

# Strict warnings matching portable UE5 / cross-platform discipline
if(MSVC)
    add_compile_options(/W4 /permissive- /utf-8 /EHsc)
else()
    add_compile_options(-Wall -Wextra -Wpedantic)
endif()

option(CL_BUILD_TESTS "Build automated unit, invariant, and determinism tests" ON)
option(CL_BUILD_CLI "Build headless CLI test and balance harness" ON)

# Phase 1 module subdirectories will be enabled incrementally in Sprints 1.1 - 1.8.
# Keeping root CMakeLists strictly clean and UE5-independent (zero Unreal headers).

enable_testing()
message(STATUS "Cricket Legends CMake skeleton configured (C++20, BuildType=${CMAKE_BUILD_TYPE})")
