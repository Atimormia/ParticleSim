# ParticleSim

A 2D particle simulation engine in C++20, used as a measurement sandbox for data-oriented design:
memory layout, spatial partitioning, custom allocators and multithreading.
Design notes, weekly plans and reports live in the [wiki](https://github.com/Atimormia/ParticleSim/wiki).

## Layout

| Path | Contents |
|---|---|
| `include/core/` | Building blocks: `Vector2D`, SoA container/fields, `FreeListPool`, `FrameArena`, `IScheduler` / `ThreadPoolScheduler` |
| `include/particlesim/` | `Particle`, `ParticleSystem<Layout>` with AoS / SoA / pool-allocated / parallel SoA layouts, `ISpatialPartition` implementations |
| `src/` | Implementations of the above |
| `benchmarks/` | Google Benchmark suite (`particlesim_bench`) |
| `tests/` | GoogleTest suite (`particlesim_tests`) |
| `examples/` | Console example (`particlesim_example`) |

## Build

Requires CMake 3.20+ and a C++20 compiler. Google Benchmark, GoogleTest and (optionally) Tracy are fetched at configure time.

```sh
# Visual Studio presets
cmake --preset dev-msvc            # RelWithDebInfo, tests + benchmarks, Tracy on
cmake --build --preset dev

cmake --preset release-msvc        # Release, benchmarks only, into build-release/
cmake --build --preset release

# Any generator
cmake -S . -B build -DCMAKE_BUILD_TYPE=Release
cmake --build build --config Release
```

### Options

| Option | Default | Effect |
|---|---|---|
| `ENABLE_TESTS` | `ON` | Build `particlesim_tests` |
| `ENABLE_BENCHMARKS` | `ON` | Build `particlesim_bench` |
| `ENABLE_TRACY` | `OFF` | Link Tracy into the benchmarks (`ZoneScoped` becomes live). Built with `TRACY_ON_DEMAND`, so it only collects while the Tracy server is connected |
| `ENABLE_COVERAGE` | `OFF` | Clang source-based coverage for the tests (ignored on other compilers) |

## Tests

```sh
ctest --test-dir build -C Release --output-on-failure
```

## Benchmarks

Always measure a `Release` build. Debug and RelWithDebInfo numbers are not comparable.

```sh
build/benchmarks/Release/particlesim_bench.exe \
    --benchmark_repetitions=5 --benchmark_report_aggregates_only=true \
    --benchmark_out=results.json --benchmark_out_format=json

# a subset
build/benchmarks/Release/particlesim_bench.exe --benchmark_filter='BM_UpdateParallel_Threads'
```

| Benchmark | Measures |
|---|---|
| `BM_Update_{AoS,SoA,Allocated,Parallel}/N` | One `ParticleSystem::update` frame with N immortal particles (count stays constant, so every iteration does the same work) |
| `BM_UpdateParallel_Threads/n/threads` | Parallel SoA update with a fixed scheduler thread count, for scaling curves |
| `BM_UpdateSoA_Reference/n` | Plain single-threaded SoA loop: the reference the parallel version has to beat |
| `BM_UniformGridBuild<T>/N` | Clearing and rebuilding a partition for N uniformly distributed particles |
| `BM_UniformGridQuery<T, cellSize>/N` | N neighborhood queries against a built grid |

Notes for reading results:
- Anything that uses the thread pool is reported in **wall time** (`/real_time`). Google Benchmark's CPU time only counts the calling thread, so it under-reports parallel work.
- `items_per_second` is particles per second, which makes different sizes directly comparable.
- CI runs the suite on shared runners. Use those results as a smoke test, and publish numbers from a quiet local machine.
