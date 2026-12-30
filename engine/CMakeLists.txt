cmake_minimum_required(VERSION 3.16)
project(waterfish VERSION 0.2.0 LANGUAGES CXX)

set(CMAKE_CXX_STANDARD 20)
set(CMAKE_CXX_STANDARD_REQUIRED ON)
set(CMAKE_CXX_EXTENSIONS OFF)

option(WATERFISH_BUILD_TESTS "Build GoogleTest unit tests" ON)
option(WATERFISH_USE_PEXT "Use BMI2 PEXT for sliding attacks (requires BMI2 CPU)" OFF)
set(WATERFISH_ARCH "generic" CACHE STRING "Target CPU architecture: generic, sse41, avx2, bmi2, native")

set(WATERFISH_CORE_SOURCES
    src/bitboard.cpp
    src/zobrist.cpp
    src/move.cpp
    src/position.cpp
    src/movegen.cpp
    src/perft.cpp
    src/transposition.cpp
    src/nnue.cpp
    src/evaluation.cpp
    src/syzygy.cpp
    src/search.cpp
    src/threading.cpp
    src/uci.cpp
)

add_library(waterfish_core STATIC ${WATERFISH_CORE_SOURCES})
target_include_directories(waterfish_core PUBLIC ${CMAKE_CURRENT_SOURCE_DIR}/include)

if(MSVC)
    target_compile_options(waterfish_core PUBLIC /W4 /O2)
else()
    target_compile_options(waterfish_core PUBLIC -Wall -Wextra -Wpedantic)
    if(NOT CMAKE_BUILD_TYPE STREQUAL "Debug")
        target_compile_options(waterfish_core PUBLIC -O3)
    endif()
endif()

if(NOT EMSCRIPTEN AND NOT MSVC)
    if(WATERFISH_ARCH STREQUAL "native")
        target_compile_options(waterfish_core PUBLIC -march=native)
    elseif(WATERFISH_ARCH STREQUAL "avx2")
        target_compile_options(waterfish_core PUBLIC -msse4.1 -mavx2 -mpopcnt)
    elseif(WATERFISH_ARCH STREQUAL "bmi2")
        target_compile_options(waterfish_core PUBLIC -msse4.1 -mavx2 -mbmi2 -mpopcnt)
        if(WATERFISH_USE_PEXT)
            target_compile_definitions(waterfish_core PUBLIC WATERFISH_USE_PEXT)
        endif()
    elseif(WATERFISH_ARCH STREQUAL "sse41")
        target_compile_options(waterfish_core PUBLIC -msse4.1 -mpopcnt)
    endif()
endif()

if(NOT EMSCRIPTEN)
    find_package(Threads REQUIRED)
    target_link_libraries(waterfish_core PUBLIC Threads::Threads)
endif()

add_executable(waterfish src/main.cpp)
target_link_libraries(waterfish PRIVATE waterfish_core)

# Produce fully standalone Windows executable when cross-compiling with MinGW
if(MINGW)
    target_link_options(waterfish PRIVATE -static -static-libgcc -static-libstdc++)
endif()

if(WATERFISH_BUILD_TESTS AND NOT EMSCRIPTEN AND NOT MINGW)
    find_package(GTest QUIET)
    if(GTest_FOUND)
        enable_testing()
        add_executable(waterfish_tests
            tests/test_bitboard.cpp
            tests/test_position.cpp
            tests/test_perft.cpp
            tests/test_nnue.cpp
            tests/test_tt.cpp
            tests/test_search.cpp
            tests/test_uci.cpp
        )
        target_link_libraries(waterfish_tests PRIVATE waterfish_core GTest::gtest_main)
        include(GoogleTest)
        gtest_discover_tests(waterfish_tests)
    else()
        message(STATUS "GoogleTest not found; skipping waterfish_tests target")
    endif()
endif()
