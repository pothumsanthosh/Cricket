add_library(cl_m05_auction_engine STATIC
    src/auction_engine.cpp
)

add_library(cl::m05_auction_engine ALIAS cl_m05_auction_engine)

target_include_directories(cl_m05_auction_engine
    PUBLIC
        ${CMAKE_CURRENT_SOURCE_DIR}/include
)

target_link_libraries(cl_m05_auction_engine
    PUBLIC
        cl::m01_core_types
        cl::m06_career_world
)

target_compile_features(cl_m05_auction_engine PUBLIC cxx_std_20)
