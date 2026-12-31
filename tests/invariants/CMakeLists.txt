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
