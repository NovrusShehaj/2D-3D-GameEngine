// Memory.cpp
// MEM-003/P03: transactional Init, idempotent Shutdown, frame arena, and
// diagnostics routed through Core/Log.
#include "Engine/Memory/Memory.hpp"

#include "Engine/Core/Log.hpp"

#include "Backing.hpp"

namespace Engine {
std::unique_ptr<LinearAllocator> Memory::s_LinearAllocator;
std::unique_ptr<PoolAllocator> Memory::s_PoolAllocator;
bool Memory::s_Initialized = false;

bool Memory::Init(const MemoryConfig &config) {
    if (s_Initialized) {
        // MEM-003: the old code leaked the previous service here by
        // overwriting owning pointers. Reject instead.
        Log::Error("Memory::Init called while already initialized; ignored");
        return false;
    }

    // Construct both resources before publishing either one. A constructor
    // failure leaves the service uninitialized and the linear allocation is
    // released by its unique_ptr.
    auto linear = std::make_unique<LinearAllocator>(config.linearSize);
    auto pool = std::make_unique<PoolAllocator>(config.poolSlotSize, config.poolSlotAlignment,
                                                config.poolSize);
    s_LinearAllocator = std::move(linear);
    s_PoolAllocator = std::move(pool);
    s_Initialized = true;
    return true;
}

void Memory::Shutdown() {
    // MEM-003: idempotent; the old code double-deleted on repeat calls.
    s_LinearAllocator.reset();
    s_PoolAllocator.reset();
    s_LinearAllocator = nullptr;
    s_PoolAllocator = nullptr;
    s_Initialized = false;
}

LinearAllocator *Memory::GetLinearAllocator() noexcept { return s_LinearAllocator.get(); }

PoolAllocator *Memory::GetPoolAllocator() noexcept { return s_PoolAllocator.get(); }

void Memory::ResetFrameArena() noexcept {
    if (s_LinearAllocator) {
        s_LinearAllocator->Clear();
    }
}

std::size_t Memory::GetLiveBackingCount() noexcept {
    return MemoryDetail::liveBackings.load(std::memory_order_relaxed);
}

bool Memory::IsInitialized() noexcept { return s_Initialized; }
} // namespace Engine
