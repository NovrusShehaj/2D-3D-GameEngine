// LinearAllocator.hpp
//
// Bump-pointer allocator over one malloc'ed region (MEM-002).
//
// Contract:
//  * Individual Deallocate() is a no-op; memory is reclaimed only by Clear().
//    Objects placement-constructed in this allocator must be destroyed by the
//    caller before Clear() if their destruction is non-trivial.
//  * Clear() resets usage to zero and invalidates all outstanding pointers;
//    GetPeak() intentionally survives Clear() (peak is a high-water mark).
//  * Zero-size allocations return nullptr. Invalid alignment (zero or not a
//    power of two) returns nullptr without state changes.
//  * Allocate never throws; constructor throws std::bad_alloc if the backing
//    malloc fails (size 0 constructs a valid, always-exhausted allocator).
#pragma once

#include "Allocator.hpp"

namespace Engine {
    class LinearAllocator : public Allocator {
    public:
        explicit LinearAllocator(std::size_t size);
        ~LinearAllocator() override;

        void* Allocate(std::size_t size,
                       std::size_t alignment = alignof(std::max_align_t)) override;
        void Deallocate(void* ptr) noexcept override;
        void Clear() noexcept override;

    private:
        unsigned char* m_Start = nullptr;
        std::size_t m_Offset = 0;
    };
}
