if (ENABLE_BENCHMARKS)
    add_executable(particlesim_bench 
        bench_layout.cpp
        bench_partitioning.cpp)
    target_link_libraries(particlesim_bench PRIVATE particlesim benchmark::benchmark)

    if (ENABLE_TRACY)
        # Tracy's own CMake defines TRACY_ENABLE on this public target.
        target_link_libraries(particlesim_bench PRIVATE Tracy::TracyClient)
    endif()
endif()
