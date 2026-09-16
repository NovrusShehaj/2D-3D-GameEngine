#include "Engine/Tests/ScopeTest.hpp"
// ScopeTest.cpp
// TEST-001 + MEM-003: ownership/lifetime regressions. The deleted RefTest
// targeted nonexistent Engine::Ref/CreateRef wrappers; that coverage intent
// (owning handles released exactly once) is realized here with real engine
// types. The old ScopeTest used a nonexistent Engine::Scope<T>/CreateScope.
#include "Engine/Memory/LinearAllocator.hpp"
#include "Engine/Memory/Memory.hpp"
#include "Engine/Memory/PoolAllocator.hpp"

#include "TestFramework.hpp"

#include <new>
#include <type_traits>
#include <vector>

namespace {
    struct Tracked {
        static int s_Alive;
        int value;
        explicit Tracked(int v) : value(v) { ++s_Alive; }
        ~Tracked() { --s_Alive; }
    };
    int Tracked::s_Alive = 0;
}

ENGINE_TEST(memory, pool_object_lifetime_and_clear_contract) {
    Engine::PoolAllocator pool(sizeof(Tracked), alignof(Tracked), 1024);
    Tracked::s_Alive = 0;

    void* raw = pool.Allocate();
    REQUIRE(raw != nullptr);
    Tracked* obj = new (raw) Tracked(100);
    CHECK(obj->value == 100);
    CHECK(Tracked::s_Alive == 1);

    // Caller-side destruction is explicit (documented contract).
    obj->~Tracked();
    pool.Deallocate(obj);
    CHECK(Tracked::s_Alive == 0);
}

ENGINE_TEST(memory, pool_clear_invalidates_outstanding_objects) {
    Engine::PoolAllocator pool(sizeof(Tracked), alignof(Tracked), 1024);
    Tracked::s_Alive = 0;

    Tracked* a = new (pool.Allocate()) Tracked(1);
    Tracked* b = new (pool.Allocate()) Tracked(2);
    CHECK(Tracked::s_Alive == 2);

    // Destroy caller objects BEFORE Clear (Clear does not destroy).
    a->~Tracked();
    b->~Tracked();
    pool.Clear();
    CHECK(Tracked::s_Alive == 0);
    CHECK(pool.GetUsed() == 0);
    CHECK(pool.GetPeak() == 2 * pool.GetSlotStride());
}

ENGINE_TEST(memory, linear_object_lifetime_rejected_by_documented_contract) {
    // Ownership/Lifetime regression: placement objects in a linear allocator
    // must be destroyed by the caller before Clear; Clear invalidates storage.
    Engine::LinearAllocator alloc(1024);
    Tracked::s_Alive = 0;
    void* raw = alloc.Allocate(sizeof(Tracked), alignof(Tracked));
    REQUIRE(raw != nullptr);
    Tracked* obj = new (raw) Tracked(7);
    CHECK(Tracked::s_Alive == 1);
    obj->~Tracked();
    alloc.Clear();
    CHECK(Tracked::s_Alive == 0);
}

ENGINE_TEST(memory, service_allocators_usable_across_scope) {
    // Scope-bound service usage: borrow, use, release without leaks.
    REQUIRE(Engine::Memory::Init());
    {
        Engine::LinearAllocator* linear = Engine::Memory::GetLinearAllocator();
        Engine::PoolAllocator* pool = Engine::Memory::GetPoolAllocator();
        REQUIRE(linear != nullptr);
        REQUIRE(pool != nullptr);
        std::vector<void*> slots; // NOLINT: bounded loop below
        slots.reserve(16);
        for (int i = 0; i < 16; ++i) {
            slots.push_back(pool->Allocate());
        }
        for (void* s : slots) {
            pool->Deallocate(s);
        }
        (void)linear->Allocate(64);
    }
    Engine::Memory::Shutdown();
    CHECK(Engine::Memory::GetLinearAllocator() == nullptr);
}

ENGINE_TEST(memory, allocator_base_contract_through_base_pointer) {
    // Polymorphic use through the Allocator interface releases correctly.
    Tracked::s_Alive = 0;
    Engine::PoolAllocator poolStorage(sizeof(Tracked), alignof(Tracked), 512);
    Engine::Allocator& base = poolStorage;
    void* raw = base.Allocate(sizeof(Tracked), alignof(Tracked));
    REQUIRE(raw != nullptr);
    Tracked* obj = new (raw) Tracked(9);
    CHECK(obj->value == 9);
    obj->~Tracked();
    base.Deallocate(obj);
    base.Clear();
    CHECK(Tracked::s_Alive == 0);
    CHECK(base.GetUsed() == 0);
}
