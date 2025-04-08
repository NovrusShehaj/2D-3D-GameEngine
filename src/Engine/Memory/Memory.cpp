// Memory.cpp
#include "Engine/Memory/Memory.hpp"

namespace Engine {
    LinearAllocator* Memory::s_LinearAllocator = nullptr;
    PoolAllocator* Memory::s_PoolAllocator = nullptr;

    void Memory::Init() {
        s_LinearAllocator = new LinearAllocator(1024 * 1024); // 1MB
        s_PoolAllocator = new PoolAllocator(64, alignof(std::max_align_t), 1024 * 64); // 64KB pool
    }

    void Memory::Shutdown() {
        delete s_LinearAllocator;
        delete s_PoolAllocator;
    }

    LinearAllocator* Memory::GetLinearAllocator() {
        return s_LinearAllocator;
    }

    PoolAllocator* Memory::GetPoolAllocator() {
        return s_PoolAllocator;
    }
}
