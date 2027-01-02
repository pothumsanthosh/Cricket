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
    add_compile_options(/W4 /permissive- /utf-8 /EHsc /Zc:__cplusplus)
else()
    add_compile_options(-Wall -Wextra -Wpedantic)
endif()

option(CL_BUILD_TESTS "Build automated unit, invariant, and determinism tests" ON)
option(CL_BUILD_CLI "Build headless CLI test and balance harness" ON)

# Engine-independent pure C++20 core modules
add_subdirectory(core/m01_core_types)
add_subdirectory(core/m02_rules_engine)
add_subdirectory(core/m03_ball_physics)
add_subdirectory(core/m06_career_world)
add_subdirectory(core/m04_match_sim)
add_subdirectory(core/m05_auction_engine)
add_subdirectory(core/m07_ai_decision_core)
add_subdirectory(core/m08_save_serializer)

enable_testing()
if(CL_BUILD_TESTS)
    add_subdirectory(tests/unit)
    add_subdirectory(tests/invariants)
    add_subdirectory(tests/balance_sim)
endif()
message(STATUS "Cricket Legends CMake skeleton configured (C++20, BuildType=${CMAKE_BUILD_TYPE})")
