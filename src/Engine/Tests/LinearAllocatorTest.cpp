#include "Engine/Tests/LinearAllocatorTest.hpp"
// LinearAllocatorTest.cpp
// TEST-001 + MEM-002: exact-limit, alignment, overflow, and Clear regressions.
// Failing-before history: old code used assert-only failure (no-op under
// NDEBUG), modulo alignment with alignment=0 (division by zero), and
// overflow-prone offset math. Tests cover both baseline behavior and regressions.
#include "Engine/Memory/LinearAllocator.hpp"

#include "../Memory/Backing.hpp"
#include "TestFramework.hpp"

#include <cstddef>
#include <cstdint>
#include <new>
#include <type_traits>

namespace {
// Tiny capacity for boundary cases; backing failure is injected separately.
constexpr std::size_t kTiny = 64;
} // namespace

ENGINE_TEST(memory, linear_basic_allocation) {
    Engine::LinearAllocator alloc(1024);
    REQUIRE(alloc.GetSize() == 1024);
    REQUIRE(alloc.GetUsed() == 0);

    void *p1 = alloc.Allocate(256);
    REQUIRE(p1 != nullptr);
    CHECK(alloc.GetUsed() == 256);

    void *p2 = alloc.Allocate(512);
    REQUIRE(p2 != nullptr);
    CHECK(alloc.GetUsed() == 768);
    CHECK(static_cast<std::uint8_t *>(p2) >= static_cast<std::uint8_t *>(p1) + 256);
}

ENGINE_TEST(memory, linear_exact_fit_and_one_byte_over) {
    Engine::LinearAllocator alloc(64);
    void *exact = alloc.Allocate(64);
    REQUIRE(exact != nullptr); // Exact fit succeeds.
    CHECK(alloc.GetUsed() == 64);
    CHECK(alloc.Allocate(1) == nullptr); // One byte over fails.
    CHECK(alloc.GetUsed() == 64);        // Failed allocation leaves state.
    CHECK(alloc.GetPeak() == 64);

    Engine::LinearAllocator tiny(64);
    REQUIRE(tiny.Allocate(63) != nullptr);
    // 1 byte remains but default alignment (16) requires padding: fails.
    CHECK(tiny.Allocate(1) == nullptr);
    CHECK(tiny.GetUsed() == 63);
}

ENGINE_TEST(memory, linear_alignment) {
    Engine::LinearAllocator alloc(1024);
    void *a1 = alloc.Allocate(1, 1);
    REQUIRE(a1 != nullptr);
    CHECK(reinterpret_cast<std::uintptr_t>(a1) % 1 == 0);
    void *a2 = alloc.Allocate(1, 2);
    REQUIRE(a2 != nullptr);
    CHECK(reinterpret_cast<std::uintptr_t>(a2) % 2 == 0);
    void *a4 = alloc.Allocate(1, 4);
    REQUIRE(a4 != nullptr);
    CHECK(reinterpret_cast<std::uintptr_t>(a4) % 4 == 0);
    void *a64 = alloc.Allocate(8, 64);
    REQUIRE(a64 != nullptr);
    CHECK(reinterpret_cast<std::uintptr_t>(a64) % 64 == 0);
    // Returned ranges always fit the buffer: total usage must never exceed
    // capacity, and sanitizers catch any out-of-bounds write in this test.
    CHECK(alloc.GetUsed() <= alloc.GetSize());
}

ENGINE_TEST(memory, linear_invalid_alignment_and_sizes) {
    Engine::LinearAllocator alloc(256);
    CHECK(alloc.Allocate(16, 0) == nullptr);       // alignment 0: UB before
    CHECK(alloc.Allocate(16, 3) == nullptr);       // non-power-of-two
    CHECK(alloc.GetUsed() == 0);                   // no state change
    CHECK(alloc.Allocate(0) == nullptr);           // zero-size policy
    CHECK(alloc.Allocate(SIZE_MAX, 1) == nullptr); // huge size, no overflow UB
    CHECK(alloc.GetUsed() == 0);
}

ENGINE_TEST(memory, linear_zero_capacity) {
    Engine::LinearAllocator alloc(0); // Valid, always exhausted.
    CHECK(alloc.Allocate(1) == nullptr);
    CHECK(alloc.GetUsed() == 0);
    CHECK(alloc.GetPeak() == 0);
}

ENGINE_TEST(memory, linear_clear_and_peak_semantics) {
    Engine::LinearAllocator alloc(1024);
    (void)alloc.Allocate(512);
    CHECK(alloc.GetPeak() == 512);
    alloc.Clear(); // Documented: invalidates all outstanding allocations.
    CHECK(alloc.GetUsed() == 0);
    CHECK(alloc.GetPeak() == 512); // Peak intentionally survives Clear.
    void *again = alloc.Allocate(1024);
    REQUIRE(again != nullptr);
    CHECK(alloc.GetUsed() == 1024);
    CHECK(alloc.GetPeak() == 1024);
    // Repeated Clear is safe.
    alloc.Clear();
    alloc.Clear();
    CHECK(alloc.GetUsed() == 0);
}

ENGINE_TEST(memory, linear_deallocate_is_noop) {
    Engine::LinearAllocator alloc(1024);
    void *p = alloc.Allocate(128);
    REQUIRE(p != nullptr);
    CHECK_NOTHROW(alloc.Deallocate(p));       // Documented no-op.
    CHECK_NOTHROW(alloc.Deallocate(nullptr)); // Documented no-op.
    CHECK(alloc.GetUsed() == 128);            // State unchanged by Deallocate.
}

ENGINE_TEST(memory, linear_allocate_failure_throws_bad_alloc) {
    // Backing malloc failure is reported in all builds (was assert-only).
    // Inject failure at the actual backing allocation seam: the
    // constructor throws rather than returning a broken object.
    bool thrown = false;
    try {
        Engine::MemoryDetail::backingFailureCountdown = 0;
        Engine::LinearAllocator huge(64);
        (void)huge;
    } catch (const std::bad_alloc &) {
        thrown = true;
    } catch (...) {
        thrown = false;
    }
    CHECK(thrown);
}

ENGINE_TEST(memory, linear_noncopyable) {
    // MEM-003: compile-time noncopyability, exercised here as documentation.
    static_assert(!std::is_copy_constructible<Engine::LinearAllocator>::value,
                  "LinearAllocator must not be copyable");
    static_assert(!std::is_copy_assignable<Engine::LinearAllocator>::value,
                  "LinearAllocator must not be copy-assignable");
    static_assert(!std::is_move_constructible<Engine::LinearAllocator>::value,
                  "LinearAllocator must not be movable");
    CHECK(true);
}
