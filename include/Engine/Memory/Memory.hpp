// Memory.hpp
//
// Global memory service (MEM-003/P03).
//
// Contract:
//  * Init(config) is transactional and idempotent-safe: calling it while
//    already initialized is rejected with a returned false / logged error
//    instead of leaking the previous service. Invalid sizes fail construction
//    without publishing partial state.
//  * Shutdown() is idempotent; after Shutdown() the getters return nullptr
//    and published state is cleared. Pointers handed out by the getters are
//    borrowed only and are invalidated by Shutdown().
//  * The linear allocator is the per-frame scratch arena. Application clears
//    it at the start of every frame; allocations made during Initialize are
//    therefore cleared before the first Update. Use the pool allocator or the
//    heap for state that must outlive a frame.
//  * The global service and borrowed allocators stay on the main thread.
//    Workers may own independent allocator instances; they must not borrow the
//    frame arena or share an allocator without external synchronization.
#pragma once

#include "LinearAllocator.hpp"
#include "PoolAllocator.hpp"

#include <cstddef>
#include <memory>

namespace Engine {

struct MemoryConfig {
    std::size_t linearSize = 1024 * 1024;
    std::size_t poolSlotSize = 64;
    std::size_t poolSlotAlignment = alignof(std::max_align_t);
    std::size_t poolSize = 64 * 1024;
};

class Memory {
  public:
    // Returns true on success; repeated Init returns false. Invalid sizes
    // throw from the allocator constructors with no published partial state.
    static bool Init(const MemoryConfig &config = {});
    static void Shutdown(); // Idempotent.

    // Borrowed pointers; nullptr before Init() and after Shutdown().
    static LinearAllocator *GetLinearAllocator() noexcept;
    static PoolAllocator *GetPoolAllocator() noexcept;

    // Clears the linear frame arena. No-op when uninitialized; peak usage is
    // preserved by LinearAllocator::Clear().
    static void ResetFrameArena() noexcept;

    // Atomic diagnostic count, including independent worker-owned allocators.
    static std::size_t GetLiveBackingCount() noexcept;

    static bool IsInitialized() noexcept;

  private:
#ifdef ENGINE_TESTING
    // Test-only seam; defined by src/Engine/Testing/TestSeams.cpp. The
    // installed header does not expose a callable testing API.
    friend struct MemoryTestAccess;
#endif

    static std::unique_ptr<LinearAllocator> s_LinearAllocator;
    static std::unique_ptr<PoolAllocator> s_PoolAllocator;
    static bool s_Initialized;
};
} // namespace Engine
