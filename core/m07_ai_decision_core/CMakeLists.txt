add_library(cl_m07_ai_decision_core STATIC
    src/auction_ai.cpp
)

add_library(cl::m07_ai_decision_core ALIAS cl_m07_ai_decision_core)

target_include_directories(cl_m07_ai_decision_core
    PUBLIC
        ${CMAKE_CURRENT_SOURCE_DIR}/include
)

target_link_libraries(cl_m07_ai_decision_core
    PUBLIC
        cl::m01_core_types
        cl::m06_career_world
        cl::m05_auction_engine
)

target_compile_features(cl_m07_ai_decision_core PUBLIC cxx_std_20)
