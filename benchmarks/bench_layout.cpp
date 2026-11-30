#include <limits>
#include "particlesim/particle_system.hpp"
#include "core/vector.hpp"
#include "core/parallel_scheduler.hpp"
#include "benchmark/benchmark.h"

#ifdef TRACY_ENABLE
#include "tracy/Tracy.hpp"
#else
#define ZoneScoped
#endif

using namespace particlesim;

// Particles never expire, so every iteration updates exactly `count` live particles.
// With a finite lifetime (e.g. 5s at 16ms/frame) all particles die after ~312
// iterations and google-benchmark spends the remaining millions of iterations
// timing an empty system.
constexpr float kImmortal = std::numeric_limits<float>::infinity();

inline Particle makeParticle(size_t i)
{
    Particle p{};
    p.velocity.x = float(i % 100) * 0.01f;
    p.velocity.y = float(i % 50) * 0.01f;
    p.lifetime = kImmortal;
    return p;
}

template <typename Layout>
void populate_system(ParticleSystem<Layout> &ps, size_t count)
{
    for (size_t i = 0; i < count; ++i)
        ps.addParticle(makeParticle(i));
}

template <typename Layout>
static void BM_Update(benchmark::State &state)
{
    const size_t count = static_cast<size_t>(state.range(0));
    ParticleSystem<Layout> ps(count);
    populate_system(ps, count);
    ps.setPartition(nullptr);

    for (auto _ : state)
    {
        ZoneScoped;
        ps.update(0.016f, true); // simulate 1 frame (~16ms)
        benchmark::ClobberMemory();
    }

    // guard against the system silently draining during the run
    if (ps.size() != count)
        state.SkipWithError("particle count changed during benchmark");

    state.SetItemsProcessed(static_cast<int64_t>(count) * state.iterations());
}

static void UpdateSizes(benchmark::internal::Benchmark *b)
{
    for (int64_t n : {1'000, 10'000, 50'000, 100'000, 250'000})
        b->Arg(n);
}

BENCHMARK_TEMPLATE(BM_Update, ParticleSystemDataAoS)->Name("BM_Update_AoS")->Apply(UpdateSizes);
BENCHMARK_TEMPLATE(BM_Update, ParticleSystemDataSoA)->Name("BM_Update_SoA")->Apply(UpdateSizes);
BENCHMARK_TEMPLATE(BM_Update, ParticleSystemDataAllocated)->Name("BM_Update_Allocated")->Apply(UpdateSizes);
// Wall time: the work runs on pool threads, which CPU time (calling thread only) does not see.
BENCHMARK_TEMPLATE(BM_Update, ParticleSystemDataSoAParallelized)->Name("BM_Update_Parallel")->Apply(UpdateSizes)->UseRealTime();

// Thread scaling of the parallel update loop: args = {particles, threads}.
// Drives the layout directly so the scheduler's thread count can be varied
// (ParticleSystem always uses hardware_concurrency).
static void BM_UpdateParallel_Threads(benchmark::State &state)
{
    const size_t count = static_cast<size_t>(state.range(0));
    const size_t threads = static_cast<size_t>(state.range(1));

    ParticleSystemDataSoAParallelized data(count);
    for (size_t i = 0; i < count; ++i)
        data.add(makeParticle(i));

    core::ThreadPoolScheduler scheduler(threads);

    for (auto _ : state)
    {
        data.updateParallel(0.016f, scheduler, false);
        benchmark::ClobberMemory();
    }

    state.SetItemsProcessed(static_cast<int64_t>(count) * state.iterations());
}

BENCHMARK(BM_UpdateParallel_Threads)
    ->ArgNames({"n", "threads"})
    ->ArgsProduct({{100'000, 1'000'000}, {1, 2, 4, 8}})
    ->UseRealTime();

// Plain single-threaded SoA loop at the same sizes: the reference the parallel
// version has to beat, with no scheduler or std::function overhead.
static void BM_UpdateSoA_Reference(benchmark::State &state)
{
    const size_t count = static_cast<size_t>(state.range(0));

    ParticleSystemDataSoA data(count);
    for (size_t i = 0; i < count; ++i)
        data.add(makeParticle(i));

    for (auto _ : state)
    {
        data.update(0.016f, false);
        benchmark::ClobberMemory();
    }

    state.SetItemsProcessed(static_cast<int64_t>(count) * state.iterations());
}

BENCHMARK(BM_UpdateSoA_Reference)->ArgName("n")->Arg(100'000)->Arg(1'000'000)->UseRealTime();

BENCHMARK_MAIN();
