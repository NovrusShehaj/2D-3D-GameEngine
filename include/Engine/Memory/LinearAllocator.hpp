// LinearAllocator.hpp
#pragma once
#include "Allocator.hpp"

namespace Engine {
    class LinearAllocator : public Allocator {
    public:
        LinearAllocator(size_t size);
        ~LinearAllocator();

        void* Allocate(size_t size, size_t alignment = alignof(std::max_align_t)) override;
        void Deallocate(void* ptr) override {}
        void Clear() override;

    private:
        void* m_Start = nullptr;
        size_t m_Offset = 0;
    };
}
