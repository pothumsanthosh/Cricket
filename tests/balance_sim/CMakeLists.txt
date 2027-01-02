add_executable(test_match_monte_carlo
    test_match_monte_carlo.cpp
)

target_link_libraries(test_match_monte_carlo
    PRIVATE
        cl::m04_match_sim
)

target_include_directories(test_match_monte_carlo
    PRIVATE
        ${CMAKE_SOURCE_DIR}/tests/common
)

add_test(NAME balance_m04_t20_10k COMMAND test_match_monte_carlo)
