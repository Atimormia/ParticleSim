cmake_minimum_required(VERSION 3.20)
project(ParticleSim VERSION 0.1.0 LANGUAGES CXX)

set(CMAKE_CXX_STANDARD 20)
set(CMAKE_CXX_STANDARD_REQUIRED ON)

# Build types
set(CMAKE_CONFIGURATION_TYPES "Debug;Release;RelWithDebInfo;Profile" CACHE STRING "" FORCE)

if (CMAKE_BUILD_TYPE STREQUAL "Profile")
    set(CMAKE_CXX_FLAGS_PROFILE "-O2 -g -fno-omit-frame-pointer" CACHE STRING "" FORCE)
endif()

# Options
option(PARTICLESIM_ENABLE_PROFILING "Enable profiling support" OFF)
option(PARTICLESIM_USE_SIMD "Enable SIMD optimizations" OFF)
option(PARTICLESIM_ENABLE_ASSERTS "Enable runtime asserts" ON)

option(ENABLE_BENCHMARKS "Build benchmarks" ON)
option(ENABLE_TESTS "Build unit tests" ON)
option(ENABLE_TRACY "Instrument benchmarks with the Tracy profiler" OFF)
option(ENABLE_COVERAGE "Instrument unit tests for source-based coverage (Clang only)" OFF)

# Warnings
if (MSVC)
    add_compile_options(/W4 /permissive-)
else()
    add_compile_options(-Wall -Wextra -Wpedantic -Werror)
endif()

include(FetchContent)

# Our -Werror is for our code. Fetched libraries get no warnings, and their headers are
# included as system headers so their warnings don't show up in our files either.
# (clang 21's -Wcharacter-conversion fires inside googletest 1.14's gtest-printers.h.)
function(treat_as_third_party)
    foreach (t ${ARGN})
        if (TARGET ${t})
            if (NOT MSVC)
                target_compile_options(${t} PRIVATE -w)
            endif()
            get_target_property(dirs ${t} INTERFACE_INCLUDE_DIRECTORIES)
            if (dirs)
                set_target_properties(${t} PROPERTIES INTERFACE_SYSTEM_INCLUDE_DIRECTORIES "${dirs}")
            endif()
        endif()
    endforeach()
endfunction()

# --------------------------
# Google Benchmark
# --------------------------
if (ENABLE_BENCHMARKS)
    FetchContent_Declare(
        benchmark
        GIT_REPOSITORY https://github.com/google/benchmark.git
        GIT_TAG v1.8.3
    )
    set(BENCHMARK_ENABLE_TESTING OFF)
    FetchContent_MakeAvailable(benchmark)
    treat_as_third_party(benchmark benchmark_main)
endif()

# --------------------------
# Tracy profiler
# --------------------------
if (ENABLE_BENCHMARKS AND ENABLE_TRACY)
    FetchContent_Declare(
        tracy
        GIT_REPOSITORY https://github.com/wolfpld/tracy.git
        GIT_TAG v0.11.1
        GIT_SHALLOW TRUE
    )
    # Only collect while a Tracy server is connected, so an instrumented
    # benchmark run without the profiler attached stays close to uninstrumented.
    set(TRACY_ON_DEMAND ON CACHE BOOL "" FORCE)
    FetchContent_MakeAvailable(tracy)
    treat_as_third_party(TracyClient)
endif()

# Library
add_library(particlesim STATIC
    src/particle.cpp
    src/particle_system.cpp
    src/spatial_partitioning.cpp
    src/parallel_scheduler.cpp
)

target_include_directories(particlesim PUBLIC ${CMAKE_CURRENT_SOURCE_DIR}/include)

# Framing (TCP framing exercise): independent of the particle engine.
# Headers are listed so IDEs that open the generated Visual Studio solution see them
# as part of a project (highlighting, navigation); listing them compiles nothing.
add_library(framing STATIC
    include/framing/header.h
    include/framing/codec.h
    include/framing/push_decoder.h
    include/framing/pull_decoder.h
    src/codec.cpp
    src/push_decoder.cpp
    src/pull_decoder.cpp
)

target_include_directories(framing PUBLIC ${CMAKE_CURRENT_SOURCE_DIR}/include)

# Socket wrapper (Milestone 2): the only code that includes the OS socket headers.
# Separate from `framing` so the codec and its tests stay free of sockets.
# One implementation file per OS, picked here; socket.h is the same for both.
if (WIN32)
    add_library(framing_socket STATIC include/framing/socket.h src/socket_win.cpp)
    target_link_libraries(framing_socket PUBLIC framing ws2_32)
else()
    add_library(framing_socket STATIC include/framing/socket.h src/socket_posix.cpp)
    target_link_libraries(framing_socket PUBLIC framing)
endif()

# Echo apps (Milestone 2). ws2_32 comes through framing_socket.
# Threads: the server uses std::thread, which needs -pthread on older Linux toolchains.
find_package(Threads REQUIRED)
foreach (app echo_server echo_client)
    add_executable(${app} apps/${app}.cpp)
    target_link_libraries(${app} PRIVATE framing_socket Threads::Threads)
endforeach()

add_subdirectory(benchmarks)

# --------------------------
# Tests
# --------------------------
if (ENABLE_TESTS)
    FetchContent_Declare(
        googletest
        URL https://github.com/google/googletest/archive/refs/tags/v1.14.0.zip
        DOWNLOAD_EXTRACT_TIMESTAMP TRUE
    )

    set(gtest_force_shared_crt ON CACHE BOOL "" FORCE)
    FetchContent_MakeAvailable(googletest)
    treat_as_third_party(gtest gtest_main gmock gmock_main)

    enable_testing()

    add_executable(particlesim_tests
        tests/test_spatial_partitioning.cpp
        tests/test_particle_system.cpp
        tests/test_particle.cpp
        tests/core/test_vector2d.cpp
        tests/core/test_allocator.cpp
        tests/core/test_scheduler.cpp
        tests/test_helpers.cpp
    )
    
    target_compile_definitions(particlesim_tests PRIVATE ENABLE_TEST_METHODS)
    target_link_libraries(particlesim_tests PRIVATE gtest_main particlesim)

    add_executable(framing_tests
        tests/test_codec.cpp
    )

    target_link_libraries(framing_tests PRIVATE gtest_main framing)

    include(GoogleTest)
    gtest_discover_tests(particlesim_tests)
    gtest_discover_tests(framing_tests)

    if (ENABLE_COVERAGE)
        if (CMAKE_CXX_COMPILER_ID MATCHES "Clang" AND NOT MSVC)
            target_compile_options(particlesim PRIVATE -fprofile-instr-generate -fcoverage-mapping)
            target_compile_options(particlesim_tests PRIVATE -fprofile-instr-generate -fcoverage-mapping)
            target_link_options(particlesim_tests PRIVATE -fprofile-instr-generate)
        else()
            message(WARNING "ENABLE_COVERAGE uses Clang source-based coverage; ignored for ${CMAKE_CXX_COMPILER_ID}")
        endif()
    endif()
endif()

# Console
add_executable(particlesim_example examples/console.cpp)
target_link_libraries(particlesim_example PRIVATE particlesim)
