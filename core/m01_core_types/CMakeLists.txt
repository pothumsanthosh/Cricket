add_library(cl_m01_core_types STATIC
    src/seeded_rng.cpp
    src/json.cpp
    src/data_loader.cpp
)

add_library(cl::m01_core_types ALIAS cl_m01_core_types)

target_include_directories(cl_m01_core_types
    PUBLIC
        ${CMAKE_CURRENT_SOURCE_DIR}/include
)

target_compile_features(cl_m01_core_types PUBLIC cxx_std_20)
