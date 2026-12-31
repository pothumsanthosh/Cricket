add_library(cl_m03_ball_physics STATIC
    src/ball_physics.cpp
)

add_library(cl::m03_ball_physics ALIAS cl_m03_ball_physics)

target_include_directories(cl_m03_ball_physics
    PUBLIC
        ${CMAKE_CURRENT_SOURCE_DIR}/include
)

target_link_libraries(cl_m03_ball_physics
    PUBLIC
        cl::m01_core_types
)

target_compile_features(cl_m03_ball_physics PUBLIC cxx_std_20)
