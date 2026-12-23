// IntegrationTest.cpp
// TEST-001 + MEM-003: service lifecycle, transactional init, idempotent
// shutdown, borrowed-getter invalidation, cross-allocator lifetime.
// Failing-before history: repeated Init leaked the service, Shutdown left
// dangling published pointers, and repeated Shutdown double-deleted.
#include "Engine/Memory/Memory.hpp"
#include "Engine/Testing/TestSeams.hpp"

#include "TestFramework.hpp"

#include <cstddef>
#include <new>
#include <stdexcept>

namespace Engine {
// Test-only helper types (MEM-003 validation seams), not part of the
// public engine API.
struct CountingLinearForTest final : LinearAllocator {
    static int s_Alive;
    explicit CountingLinearForTest(std::size_t size) : LinearAllocator(size) { ++s_Alive; }
    ~CountingLinearForTest() override { --s_Alive; }
};
int CountingLinearForTest::s_Alive = 0;
} // namespace Engine

ENGINE_TEST(memory, service_init_shutdown_basic) {
    CHECK(Engine::Memory::Init());
    CHECK(Engine::Memory::IsInitialized());
    REQUIRE(Engine::Memory::GetLinearAllocator() != nullptr);
    REQUIRE(Engine::Memory::GetPoolAllocator() != nullptr);

    // Cross-allocator lifetime: both services are usable together.
    void *l = Engine::Memory::GetLinearAllocator()->Allocate(128);
    void *p = Engine::Memory::GetPoolAllocator()->Allocate();
    REQUIRE(l != nullptr);
    REQUIRE(p != nullptr);
    Engine::Memory::GetPoolAllocator()->Deallocate(p);

    Engine::Memory::Shutdown();
    CHECK(!Engine::Memory::IsInitialized());
    // MEM-003: getters must return nullptr after Shutdown (no dangling).
    CHECK(Engine::Memory::GetLinearAllocator() == nullptr);
    CHECK(Engine::Memory::GetPoolAllocator() == nullptr);
}

ENGINE_TEST(memory, service_repeated_init_rejected_without_leak) {
    CHECK(Engine::Memory::Init());
    void *before = Engine::Memory::GetLinearAllocator();
    CHECK(!Engine::Memory::Init()); // Rejected; must not leak the service.
    CHECK(Engine::Memory::GetLinearAllocator() == before);

    Engine::Memory::Shutdown();
    CHECK(Engine::Memory::Init()); // Restart after shutdown works.
    Engine::Memory::Shutdown();
}

ENGINE_TEST(memory, service_shutdown_idempotent) {
    Engine::Memory::Shutdown(); // Never initialized: safe.
    CHECK(Engine::Memory::Init());
    Engine::Memory::Shutdown();
    Engine::Memory::Shutdown(); // Old code double-deleted here.
    CHECK(!Engine::Memory::IsInitialized());
    CHECK(Engine::Memory::GetLinearAllocator() == nullptr);
    CHECK(Engine::Memory::GetPoolAllocator() == nullptr);
}

ENGINE_TEST(memory, service_rollback_on_partial_failure) {
    // MEM-003: second-resource failure injection must leave no partial state.
    Engine::CountingLinearForTest::s_Alive = 0;
    CHECK(!Engine::Testing::InitMemoryForTesting(new Engine::CountingLinearForTest(1024), nullptr));
    CHECK(!Engine::Memory::IsInitialized());
    CHECK(Engine::Memory::GetLinearAllocator() == nullptr);
    CHECK(Engine::Memory::GetPoolAllocator() == nullptr);
    CHECK(Engine::CountingLinearForTest::s_Alive == 0); // Rolled back exactly.
}

ENGINE_TEST(memory, service_pool_backing_failure_rolls_back) {
    // Pool construction failure (capacity below one slot) must never reach
    // the service: construct-inject the failure first, then prove Init
    // still rolls back the linear side when the pool argument is missing.
    Engine::CountingLinearForTest::s_Alive = 0;
    bool threw = false;
    try {
        Engine::PoolAllocator failing(64, alignof(std::max_align_t), 32); // throws invalid_argument
        (void)failing;
    } catch (const std::invalid_argument &) {
        threw = true;
    }
    CHECK(threw);
    // Service-level rollback with a null pool resource:
    CHECK(!Engine::Testing::InitMemoryForTesting(new Engine::CountingLinearForTest(1024), nullptr));
    CHECK(Engine::CountingLinearForTest::s_Alive == 0);
    CHECK(!Engine::Memory::IsInitialized());
}

ENGINE_TEST(memory, service_destruction_counts_exact) {
    // 100 full lifecycle cycles: resources created == destroyed (MEM-003).
    Engine::CountingLinearForTest::s_Alive = 0;
    for (int i = 0; i < 100; ++i) {
        CHECK(Engine::Testing::InitMemoryForTesting(
            new Engine::CountingLinearForTest(4096),
            new Engine::PoolAllocator(64, alignof(std::max_align_t), 4096)));
        CHECK(Engine::CountingLinearForTest::s_Alive == 1);
        Engine::Memory::Shutdown();
        CHECK(Engine::CountingLinearForTest::s_Alive == 0);
    }
}

#include "AllocationProbe.hpp"
ENGINE_TEST(memory, actual_second_backing_failure_is_transactional) {
    const auto before = Engine::Memory::GetLiveBackingCount();
    Engine::Testing::SetBackingFailureCountdown(1);
    REQUIRE_THROWS_AS(Engine::Memory::Init(), std::bad_alloc);
    Engine::Testing::ResetBackingFailureCountdown();
    CHECK(!Engine::Memory::IsInitialized());
    CHECK(Engine::Memory::GetLiveBackingCount() == before);
    CHECK(Engine::Memory::GetLinearAllocator() == nullptr);
}
ENGINE_TEST(memory, steady_state_allocators_do_not_allocate_metadata) {
    Engine::PoolAllocator pool(64, alignof(std::max_align_t), 4096);
    Engine::LinearAllocator linear(4096);
    const std::size_t before = Probe::allocations;
    for (int i = 0; i < 1000; ++i) {
        auto *p = pool.Allocate();
        pool.Deallocate(p);
        linear.Allocate(16);
        linear.Clear();
    }
    CHECK(Probe::allocations == before);
}

ENGINE_TEST(memory, config_sizes_and_frame_arena) {
    Engine::MemoryConfig config;
    config.linearSize = 4096;
    config.poolSlotSize = 32;
    config.poolSize = 1024;

    const auto backingsBefore = Engine::Memory::GetLiveBackingCount();
    REQUIRE(Engine::Memory::Init(config));
    CHECK(Engine::Memory::GetLinearAllocator() != nullptr);
    CHECK(Engine::Memory::GetPoolAllocator() != nullptr);
    CHECK(Engine::Memory::GetLinearAllocator()->GetSize() == 4096);
    CHECK(Engine::Memory::GetPoolAllocator()->GetSize() == 1024);
    CHECK(Engine::Memory::GetPoolAllocator()->GetSlotCount() >= 1);
    CHECK(Engine::Memory::GetLiveBackingCount() == backingsBefore + 2);

    auto *arena = Engine::Memory::GetLinearAllocator();
    CHECK(arena->Allocate(64) != nullptr);
    CHECK(arena->GetUsed() == 64);
    Engine::Memory::ResetFrameArena();
    CHECK(arena->GetUsed() == 0);
    CHECK(arena->Allocate(64) != nullptr);

    // Exhaustion is deterministic and leaves the arena usable after reset.
    while (arena->Allocate(64) != nullptr) {
    }
    CHECK(arena->Allocate(1) == nullptr);
    Engine::Memory::ResetFrameArena();
    CHECK(arena->Allocate(64) != nullptr);

    Engine::Memory::Shutdown();
    CHECK(Engine::Memory::GetLiveBackingCount() == backingsBefore);
}

ENGINE_TEST(memory, invalid_config_is_transactional) {
    Engine::MemoryConfig config;
    config.poolSize = 1; // Cannot hold one slot; PoolAllocator must reject it.
    REQUIRE_THROWS_AS(Engine::Memory::Init(config), std::invalid_argument);
    CHECK(!Engine::Memory::IsInitialized());
    CHECK(Engine::Memory::GetLinearAllocator() == nullptr);
    CHECK(Engine::Memory::GetPoolAllocator() == nullptr);
}
