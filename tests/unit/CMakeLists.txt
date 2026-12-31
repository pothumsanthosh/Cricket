add_executable(test_m01_core_types
    test_m01_core_types.cpp
)

target_link_libraries(test_m01_core_types
    PRIVATE
        cl::m01_core_types
)

target_compile_definitions(test_m01_core_types
    PRIVATE
        CL_PROJECT_DATA_DIR="${CMAKE_SOURCE_DIR}/data"
)

add_test(NAME unit_m01_core_types COMMAND test_m01_core_types)
