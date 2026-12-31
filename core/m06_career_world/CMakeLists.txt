add_library(cl_m06_career_world STATIC
    src/team_manager.cpp
)

add_library(cl::m06_career_world ALIAS cl_m06_career_world)

target_include_directories(cl_m06_career_world
    PUBLIC
        ${CMAKE_CURRENT_SOURCE_DIR}/include
)

target_link_libraries(cl_m06_career_world
    PUBLIC
        cl::m01_core_types
)

target_compile_features(cl_m06_career_world PUBLIC cxx_std_20)
