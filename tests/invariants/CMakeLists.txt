add_executable(test_auction_invariants
    test_auction_invariants.cpp
)

target_link_libraries(test_auction_invariants
    PRIVATE
        cl::m05_auction_engine
)

target_compile_definitions(test_auction_invariants
    PRIVATE
        CL_PROJECT_DATA_DIR="${CMAKE_SOURCE_DIR}/data"
)

add_test(NAME invariant_m05_auction_fuzz COMMAND test_auction_invariants)

add_executable(test_ai_auction_sim
    test_ai_auction_sim.cpp
)

target_link_libraries(test_ai_auction_sim
    PRIVATE
        cl::m07_ai_decision_core
)

target_compile_definitions(test_ai_auction_sim
    PRIVATE
        CL_PROJECT_DATA_DIR="${CMAKE_SOURCE_DIR}/data"
)

add_test(NAME invariant_m07_ai_auction_sim COMMAND test_ai_auction_sim)

add_executable(test_rules_physics_sanity
    test_rules_physics_sanity.cpp
)

target_link_libraries(test_rules_physics_sanity
    PRIVATE
        cl::m02_rules_engine
        cl::m03_ball_physics
)

add_test(NAME invariant_m02_m03_delivery_sanity COMMAND test_rules_physics_sanity)

add_executable(test_match_invariants
    test_match_invariants.cpp
)

target_link_libraries(test_match_invariants
    PRIVATE
        cl::m04_match_sim
)

target_include_directories(test_match_invariants
    PRIVATE
        ${CMAKE_SOURCE_DIR}/tests/common
)

add_test(NAME invariant_m04_match_audit COMMAND test_match_invariants)

add_executable(test_save_resume_determinism
    test_save_resume_determinism.cpp
)

target_link_libraries(test_save_resume_determinism
    PRIVATE
        cl::m08_save_serializer
        cl::m07_ai_decision_core
)

target_include_directories(test_save_resume_determinism
    PRIVATE
        ${CMAKE_SOURCE_DIR}/tests/common
)

target_compile_definitions(test_save_resume_determinism
    PRIVATE
        CL_PROJECT_DATA_DIR="${CMAKE_SOURCE_DIR}/data"
)

add_test(NAME invariant_m08_save_resume_determinism COMMAND test_save_resume_determinism)
