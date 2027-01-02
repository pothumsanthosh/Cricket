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

add_executable(test_m07_ai_decision_core
    test_m07_ai_decision_core.cpp
)

target_link_libraries(test_m07_ai_decision_core
    PRIVATE
        cl::m07_ai_decision_core
)

target_compile_definitions(test_m07_ai_decision_core
    PRIVATE
        CL_PROJECT_DATA_DIR="${CMAKE_SOURCE_DIR}/data"
)

add_test(NAME unit_m07_ai_decision_core COMMAND test_m07_ai_decision_core)

add_executable(test_m02_rules_engine
    test_m02_rules_engine.cpp
)

target_link_libraries(test_m02_rules_engine
    PRIVATE
        cl::m02_rules_engine
)

target_compile_definitions(test_m02_rules_engine
    PRIVATE
        CL_PROJECT_DATA_DIR="${CMAKE_SOURCE_DIR}/data"
)

add_test(NAME unit_m02_rules_engine COMMAND test_m02_rules_engine)

add_executable(test_m03_ball_physics
    test_m03_ball_physics.cpp
)

target_link_libraries(test_m03_ball_physics
    PRIVATE
        cl::m03_ball_physics
)

add_test(NAME unit_m03_ball_physics COMMAND test_m03_ball_physics)

add_executable(test_m04_match_sim
    test_m04_match_sim.cpp
)

target_link_libraries(test_m04_match_sim
    PRIVATE
        cl::m04_match_sim
)

target_include_directories(test_m04_match_sim
    PRIVATE
        ${CMAKE_SOURCE_DIR}/tests/common
)

add_test(NAME unit_m04_match_sim COMMAND test_m04_match_sim)

add_executable(test_m08_save_serializer
    test_m08_save_serializer.cpp
)

target_link_libraries(test_m08_save_serializer
    PRIVATE
        cl::m08_save_serializer
)

target_include_directories(test_m08_save_serializer
    PRIVATE
        ${CMAKE_SOURCE_DIR}/tests/common
)

target_compile_definitions(test_m08_save_serializer
    PRIVATE
        CL_PROJECT_DATA_DIR="${CMAKE_SOURCE_DIR}/data"
)

add_test(NAME unit_m08_save_serializer COMMAND test_m08_save_serializer)
