#include "Engine/Tests/StressTest.hpp"
// StressTest.cpp
// TEST-001 + PERF-001: bounded randomized reuse/exhaustion correctness
// stress. The old version measured nothing (no clock, no invariants) and ran
// inside Application; timing now lives in benchmarks/FoundationBench.cpp and
// this file proves correctness under churn.
#include "Engine/Memory/LinearAllocator.hpp"
#include "Engine/Memory/PoolAllocator.hpp"

#include "TestFramework.hpp"

#include <cstddef>
#include <cstdint>
#include <vector>

namespace {
// Deterministic xorshift so failures are reproducible.
std::uint64_t NextRandom(std::uint64_t &state) {
    state ^= state << 13;
    state ^= state >> 7;
    state ^= state << 17;
    return state;
}
} // namespace

ENGINE_TEST(memory, stress_pool_randomized_reuse_invariants) {
    Engine::PoolAllocator pool(64, 16, 64 * 1024);
    const std::size_t capacity = pool.GetSlotCount();
    REQUIRE(capacity >= 1000);

    std::vector<void *> outstanding;
    outstanding.reserve(capacity);
    std::uint64_t rng = 0x9E3779B97F4A7C15ull;

    // Interleave allocate/free beyond capacity: exhaustion must stay
    // deterministic and counters must track exactly.
    for (int round = 0; round < 4; ++round) {
        while (true) {
            void *p = pool.Allocate();
            if (p == nullptr)
                break;
            outstanding.push_back(p);
        }
        CHECK(pool.GetOutstandingCount() == outstanding.size());
        CHECK(pool.GetUsed() == outstanding.size() * pool.GetSlotStride());

        // Free a deterministic half.
        const std::size_t keepFrom = outstanding.size() / 2;
        for (std::size_t i = 0; i < keepFrom; ++i) {
            pool.Deallocate(outstanding[i]);
        }
        outstanding.erase(outstanding.begin(), outstanding.begin() + static_cast<long>(keepFrom));
        CHECK(pool.GetOutstandingCount() == outstanding.size());

        // Refill with randomized interleaving.
        std::size_t guard = 0;
        while (guard++ < capacity + 10) {
            if (NextRandom(rng) % 4 == 0 && !outstanding.empty()) {
                const std::size_t idx = NextRandom(rng) % outstanding.size();
                pool.Deallocate(outstanding[idx]);
                outstanding.erase(outstanding.begin() + static_cast<long>(idx));
            } else {
                void *p = pool.Allocate();
                if (p != nullptr) {
                    outstanding.push_back(p);
                }
            }
            if (outstanding.size() == capacity)
                break;
        }
        CHECK(pool.GetOutstandingCount() == outstanding.size());
    }

    // Full teardown: free everything, then the pool must be fully reusable.
    for (void *p : outstanding) {
        pool.Deallocate(p);
    }
    CHECK(pool.GetOutstandingCount() == 0);
    CHECK(pool.GetUsed() == 0);
    void *fresh = pool.Allocate();
    REQUIRE(fresh != nullptr);
}

ENGINE_TEST(memory, stress_linear_bounded_exhaustion) {
    Engine::LinearAllocator alloc(256 * 1024);
    std::vector<std::pair<std::size_t, void *>> live;
    live.reserve(4096);
    std::uint64_t rng = 0x1234567890ABCDEFull;

    for (int i = 0; i < 4096; ++i) {
        const std::size_t request = 8 + (NextRandom(rng) % 512);
        const std::size_t usedBefore = alloc.GetUsed();
        void *p = alloc.Allocate(request, 8);
        if (p != nullptr) {
            live.emplace_back(request, p);
            // Exact bump semantics: used = alignUp(prev, 8) + request.
            const std::size_t expectedUsed =
                ((usedBefore + 7) & ~static_cast<std::size_t>(7)) + request;
            CHECK(alloc.GetUsed() == expectedUsed);
        } else {
            // Failure must leave state unchanged and stay failed.
            CHECK(alloc.GetUsed() == usedBefore);
            CHECK(alloc.Allocate(request, 8) == nullptr);
        }
    }
    CHECK(alloc.GetUsed() <= alloc.GetSize());
    CHECK(alloc.GetPeak() == alloc.GetUsed());

    // Clear invalidates everything in one step (documented contract).
    alloc.Clear();
    CHECK(alloc.GetUsed() == 0);
    CHECK(alloc.GetPeak() > 0); // Peak survives by contract.
    live.clear();
}
