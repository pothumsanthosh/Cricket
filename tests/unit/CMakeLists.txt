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

add_executable(test_m06_career_world
    test_m06_career_world.cpp
)

target_link_libraries(test_m06_career_world
    PRIVATE
        cl::m06_career_world
)

target_compile_definitions(test_m06_career_world
    PRIVATE
        CL_PROJECT_DATA_DIR="${CMAKE_SOURCE_DIR}/data"
)

add_test(NAME unit_m06_career_world COMMAND test_m06_career_world)

add_executable(test_m05_auction_engine
    test_m05_auction_engine.cpp
)

target_link_libraries(test_m05_auction_engine
    PRIVATE
        cl::m05_auction_engine
)

target_compile_definitions(test_m05_auction_engine
    PRIVATE
        CL_PROJECT_DATA_DIR="${CMAKE_SOURCE_DIR}/data"
)

add_test(NAME unit_m05_auction_engine COMMAND test_m05_auction_engine)
