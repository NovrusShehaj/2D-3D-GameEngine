// Memory.hpp
//
// Global memory service (MEM-003).
//
// Contract:
//  * Init() is transactional and idempotent-safe: calling it while already
//    initialized is rejected with a returned false / logged error instead of
//    leaking the previous service (the old code overwrote owning pointers).
//  * Shutdown() is idempotent; after Shutdown() the getters return nullptr
//    and published state is cleared. Pointers handed out by the getters are
//    borrowed only and are invalidated by Shutdown().
//  * Single-thread ownership: the service is not synchronized.
//  * If the second resource fails to allocate, the first is rolled back so
//    Init() never leaves partial state behind.
#pragma once

#include "LinearAllocator.hpp"
#include <memory>
#include "PoolAllocator.hpp"

namespace Engine {
    class Memory {
    public:
        // Returns true on success; repeated Init returns false. Allocation failure
        // throws with no published partial state.
        static bool Init();
        static void Shutdown(); // Idempotent.

        // Borrowed pointers; nullptr before Init() and after Shutdown().
        static LinearAllocator* GetLinearAllocator() noexcept;
        static PoolAllocator* GetPoolAllocator() noexcept;

        static bool IsInitialized() noexcept;

        // DI seam for failure-injection tests (MEM-003 validation); ownership
        // transfers to the service. Not intended for application code.
        static bool InitForTesting(LinearAllocator* linear, PoolAllocator* pool);

    private:
        static std::unique_ptr<LinearAllocator> s_LinearAllocator;
        static std::unique_ptr<PoolAllocator> s_PoolAllocator;
        static bool s_Initialized;
    };
}
