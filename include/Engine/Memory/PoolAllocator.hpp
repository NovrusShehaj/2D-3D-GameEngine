// PoolAllocator.hpp
#pragma once
#include "Allocator.hpp"
#include <cstdint>

namespace Engine {
    class PoolAllocator : public Allocator {
    public:
        PoolAllocator(size_t objectSize, size_t objectAlignment, size_t size);
        ~PoolAllocator();

        void* Allocate(size_t size, size_t alignment = alignof(std::max_align_t)) override;
        void Deallocate(void* ptr) override;
        void Clear() override;

    private:
        void** m_FreeList = nullptr;
        void* m_Start = nullptr;
        size_t m_ObjectSize;
    };
}
