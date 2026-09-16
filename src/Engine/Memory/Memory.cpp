// Memory.cpp
// MEM-003: transactional Init, idempotent Shutdown, no dangling publication.
#include "Engine/Memory/Memory.hpp"

#include <iostream>

namespace Engine {
    std::unique_ptr<LinearAllocator> Memory::s_LinearAllocator;
    std::unique_ptr<PoolAllocator> Memory::s_PoolAllocator;
    bool Memory::s_Initialized = false;

    bool Memory::Init() {
        if (s_Initialized) {
            // MEM-003: the old code leaked the previous service here by
            // overwriting owning pointers. Reject instead.
            std::cerr << "Memory::Init called while already initialized; ignored\n";
            return false;
        }
        auto linear = std::make_unique<LinearAllocator>(1024 * 1024);
        auto pool = std::make_unique<PoolAllocator>(64, alignof(std::max_align_t), 1024 * 64);
        s_LinearAllocator = std::move(linear);
        s_PoolAllocator = std::move(pool);
        s_Initialized = true;
        return true;
    }

    bool Memory::InitForTesting(LinearAllocator* linear, PoolAllocator* pool) {
        if (s_Initialized) {
            delete linear;
            delete pool;
            std::cerr << "Memory::InitForTesting called while initialized; rejected\n";
            return false;
        }
        if (linear == nullptr || pool == nullptr) {
            // Transactional: never publish partial state (MEM-003).
            delete linear;
            delete pool;
            return false;
        }
        s_LinearAllocator.reset(linear);
        s_PoolAllocator.reset(pool);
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

    LinearAllocator* Memory::GetLinearAllocator() noexcept {
        return s_LinearAllocator.get();
    }

    PoolAllocator* Memory::GetPoolAllocator() noexcept {
        return s_PoolAllocator.get();
    }

    bool Memory::IsInitialized() noexcept {
        return s_Initialized;
    }
}
