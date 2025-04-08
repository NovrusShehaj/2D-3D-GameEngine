// Memory.hpp
#pragma once

#include "LinearAllocator.hpp"
#include "PoolAllocator.hpp"

namespace Engine {
    class Memory {
    public:
        static void Init();
        static void Shutdown();

        static LinearAllocator* GetLinearAllocator();
        static PoolAllocator* GetPoolAllocator();

    private:
        static LinearAllocator* s_LinearAllocator;
        static PoolAllocator* s_PoolAllocator;
    };
}
