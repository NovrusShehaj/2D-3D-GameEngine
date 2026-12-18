// PoolAllocatorTest.cpp
// TEST-001 + MEM-001: constructor bounds, alignment guarantees, exhaustion,
// reuse, and invalid-free regressions. Failing-before history: the old code
// underflowed on size < stride, wrote misaligned free-list pointers, ignored
// alignment, and dereferenced arbitrary pointers in Deallocate.
#include "Engine/Memory/PoolAllocator.hpp"
#include "Engine/Testing/TestSeams.hpp"

#include "TestFramework.hpp"

#include <cstddef>
#include <cstdint>
#include <new>
#include <stdexcept>
#include <type_traits>

namespace {
// The pool's documented alignment limit: 16 on x86-64 Linux, 8 on MSVC x64.
constexpr std::size_t kMaxAlign = alignof(std::max_align_t);
} // namespace

ENGINE_TEST(memory, pool_constructor_validates_stride_alignment) {
    // MEM-001: alignment must be a power of two <= max_align_t.
    REQUIRE_THROWS_AS(Engine::PoolAllocator(64, 0, 1024), std::invalid_argument);
    REQUIRE_THROWS_AS(Engine::PoolAllocator(64, 3, 1024), std::invalid_argument);
    // Over-aligned backing guarantee cannot be honored by malloc storage.
    REQUIRE_THROWS_AS(Engine::PoolAllocator(64, kMaxAlign * 2, 4096), std::invalid_argument);
    REQUIRE_THROWS_AS(Engine::PoolAllocator(64, 64, 4096), std::invalid_argument);
}

ENGINE_TEST(memory, pool_constructor_rejects_capacity_below_one_slot) {
    // MEM-001: previously `numObjects - 1` underflowed here and wrote out of
    // bounds during construction.
    REQUIRE_THROWS_AS(Engine::PoolAllocator(64, kMaxAlign, 0), std::invalid_argument);
    REQUIRE_THROWS_AS(Engine::PoolAllocator(64, kMaxAlign, 32), std::invalid_argument);
    REQUIRE_THROWS_AS(Engine::PoolAllocator(64, kMaxAlign, 63), std::invalid_argument);
    // One slot fits.
    Engine::PoolAllocator ok(64, kMaxAlign, 64);
    CHECK(ok.GetSlotCount() == 1);
    void *slot = ok.Allocate();
    REQUIRE(slot != nullptr);
    CHECK(ok.Allocate() == nullptr); // Exhausted.
}

ENGINE_TEST(memory, pool_stride_is_aligned_and_covers_size) {
    Engine::PoolAllocator pool(64, kMaxAlign, 1024 * 64);
    CHECK(pool.GetSlotStride() == 64);
    CHECK(pool.GetSlotCount() == (64 * 1024) / 64);

    Engine::PoolAllocator odd(13, 8, 1024); // Odd object size, 8-byte align.
    CHECK(odd.GetSlotStride() == 16);       // max(13, 8) rounded to 8 => 16
    void *s1 = odd.Allocate();
    void *s2 = odd.Allocate();
    REQUIRE(s1 != nullptr);
    REQUIRE(s2 != nullptr);
    CHECK(reinterpret_cast<std::uintptr_t>(s1) % 8 == 0);
    CHECK(reinterpret_cast<std::uintptr_t>(s2) % 8 == 0);
    CHECK(reinterpret_cast<std::uintptr_t>(s2) - reinterpret_cast<std::uintptr_t>(s1) == 16);

    Engine::PoolAllocator small(1, kMaxAlign, 1024); // Size < alignment: stride = alignment.
    CHECK(small.GetSlotStride() == kMaxAlign);
    void *s3 = small.Allocate();
    REQUIRE(s3 != nullptr);
    CHECK(reinterpret_cast<std::uintptr_t>(s3) % kMaxAlign == 0);
}

ENGINE_TEST(memory, pool_exhaustion_and_reuse) {
    Engine::PoolAllocator pool(32, kMaxAlign, 1024);
    const std::size_t slots = 1024 / 32; // 32 is already a multiple of either alignment
    CHECK(pool.GetSlotCount() == slots);

    std::vector<void *> ptrs;
    ptrs.reserve(slots);
    for (std::size_t i = 0; i < slots; ++i) {
        void *p = pool.Allocate();
        REQUIRE(p != nullptr);
        ptrs.push_back(p);
    }
    CHECK(pool.Allocate() == nullptr); // Exhausted: deterministic failure.
    CHECK(pool.GetUsed() == slots * 32);
    CHECK(pool.GetPeak() == slots * 32);
    CHECK(pool.GetOutstandingCount() == slots);

    // Free one in the middle, then reuse.
    pool.Deallocate(ptrs[slots / 2]);
    CHECK(pool.GetOutstandingCount() == slots - 1);
    void *reused = pool.Allocate();
    REQUIRE(reused != nullptr);
    CHECK(reused == ptrs[slots / 2]);
    CHECK(pool.GetOutstandingCount() == slots);
}

ENGINE_TEST(memory, pool_invalid_frees_are_noops) {
    Engine::PoolAllocator pool(64, kMaxAlign, 1024);
    void *a = pool.Allocate();
    REQUIRE(a != nullptr);

    const std::size_t usedBefore = pool.GetUsed();
    const std::size_t outBefore = pool.GetOutstandingCount();

    CHECK_NOTHROW(pool.Deallocate(nullptr)); // Documented no-op.
    CHECK(pool.GetUsed() == usedBefore);

    static std::size_t foreign;
    CHECK_NOTHROW(pool.Deallocate(&foreign)); // Foreign pointer: no-op, no write.
    CHECK(pool.GetUsed() == usedBefore);

    // Interior pointer (offset 8 into the slot): no write, no corruption.
    CHECK_NOTHROW(pool.Deallocate(static_cast<char *>(a) + 8));
    CHECK(pool.GetOutstandingCount() == outBefore);

    // Real free then double free: second must be a no-op.
    pool.Deallocate(a);
    CHECK(pool.GetOutstandingCount() == outBefore - 1);
    CHECK_NOTHROW(pool.Deallocate(a)); // Double free: no-op (was UB/cycle).
    CHECK(pool.GetOutstandingCount() == outBefore - 1);
}

ENGINE_TEST(memory, pool_clear_rebuilds_and_keeps_peak) {
    Engine::PoolAllocator pool(64, kMaxAlign, 1024);
    for (int i = 0; i < 8; ++i) {
        REQUIRE(pool.Allocate() != nullptr);
    }
    CHECK(pool.GetPeak() == 8 * pool.GetSlotStride());
    pool.Clear(); // Documented: invalidates all outstanding slots.
    CHECK(pool.GetUsed() == 0);
    CHECK(pool.GetPeak() == 8 * pool.GetSlotStride()); // Peak survives.
    CHECK(pool.GetOutstandingCount() == 0);
    void *fresh = pool.Allocate();
    REQUIRE(fresh != nullptr);
}

ENGINE_TEST(memory, pool_counters_survive_invalid_requests) {
    Engine::PoolAllocator pool(64, kMaxAlign, 1024);
    CHECK(pool.Allocate(1000000, 4096) == nullptr);
    CHECK(pool.Allocate(0, 1) == nullptr);
    CHECK(pool.Allocate(1, 0) == nullptr);
    CHECK(pool.Allocate(1, 3) == nullptr);
    CHECK(pool.GetOutstandingCount() == 0);
    CHECK(pool.GetUsed() == 0);
}

ENGINE_TEST(memory, pool_noncopyable) {
    static_assert(!std::is_copy_constructible<Engine::PoolAllocator>::value,
                  "PoolAllocator must not be copyable");
    static_assert(!std::is_move_constructible<Engine::PoolAllocator>::value,
                  "PoolAllocator must not be movable");
    CHECK(true);
}

ENGINE_TEST(memory, pool_bad_alloc_on_backing_failure) {
    bool thrown = false;
    try {
        Engine::Testing::SetBackingFailureCountdown(0);
        Engine::PoolAllocator pool(64, kMaxAlign, 1024);
        (void)pool;
    } catch (const std::bad_alloc &) {
        thrown = true;
    } catch (...) {
    }
    Engine::Testing::ResetBackingFailureCountdown();
    CHECK(thrown);
}

ENGINE_TEST(memory, pool_odd_pointer_alignment_and_overflow) {
    for (std::size_t alignment : {std::size_t(1), alignof(void *), kMaxAlign}) {
        Engine::PoolAllocator pool(13, alignment, 128);
        while (void *p = pool.Allocate()) {
            CHECK(reinterpret_cast<std::uintptr_t>(p) % alignment == 0);
        }
        pool.Clear();
        pool.Clear();
        CHECK(pool.GetUsed() == 0);
    }
    REQUIRE_THROWS_AS(Engine::PoolAllocator(SIZE_MAX, 8, SIZE_MAX), std::invalid_argument);
}
