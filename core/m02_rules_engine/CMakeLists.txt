add_library(cl_m02_rules_engine STATIC
    src/rules_engine.cpp
)

add_library(cl::m02_rules_engine ALIAS cl_m02_rules_engine)

target_include_directories(cl_m02_rules_engine
    PUBLIC
        ${CMAKE_CURRENT_SOURCE_DIR}/include
)

target_link_libraries(cl_m02_rules_engine
    PUBLIC
        cl::m01_core_types
)

target_compile_features(cl_m02_rules_engine PUBLIC cxx_std_20)
