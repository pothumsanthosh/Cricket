add_library(cl_m04_match_sim STATIC
    src/tactical_controller.cpp
    src/match_sim.cpp
)

add_library(cl::m04_match_sim ALIAS cl_m04_match_sim)

target_include_directories(cl_m04_match_sim
    PUBLIC
        ${CMAKE_CURRENT_SOURCE_DIR}/include
)

target_link_libraries(cl_m04_match_sim
    PUBLIC
        cl::m01_core_types
        cl::m02_rules_engine
        cl::m03_ball_physics
        cl::m06_career_world
)

target_compile_features(cl_m04_match_sim PUBLIC cxx_std_20)
