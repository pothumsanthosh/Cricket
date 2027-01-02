add_library(cl_m08_save_serializer STATIC
    src/save_codec.cpp
    src/save_storage.cpp
)

add_library(cl::m08_save_serializer ALIAS cl_m08_save_serializer)

target_include_directories(cl_m08_save_serializer
    PUBLIC
        ${CMAKE_CURRENT_SOURCE_DIR}/include
)

target_link_libraries(cl_m08_save_serializer
    PUBLIC
        cl::m01_core_types
        cl::m02_rules_engine
        cl::m03_ball_physics
        cl::m04_match_sim
        cl::m05_auction_engine
        cl::m06_career_world
)

target_compile_features(cl_m08_save_serializer PUBLIC cxx_std_20)
