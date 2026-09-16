// PoolAllocator.hpp
//
// Fixed-size slot pool over one malloc'ed region (MEM-001).
//
// Contract:
//  * All slots share the stride configured at construction:
//      stride = round_up(max(objectSize, sizeof(void*)),
//                        max(objectAlignment, alignof(void*)))
//    so every returned slot honors objectAlignment and can hold a free-list
//    pointer. objectAlignment must be a power of two no greater than
//    alignof(std::max_align_t) (the malloc backing guarantee); over-aligned
//    requests are rejected at construction, not silently ignored.
//  * Allocate rejects zero/oversized size and incompatible alignment without
//    consuming a slot. Allocate() requests the configured object size/alignment.
//  * Deallocate accepts only pointers previously returned by Allocate() from
//    this pool while still outstanding. Null, foreign, interior, or double
//    frees are deterministic no-ops that leave state unchanged. Never throws.
//  * Clear() rebuilds the free list, invalidating all outstanding slots.
//  * Construction throws std::bad_alloc when malloc fails and
//    std::invalid_argument for configurations that cannot form even one
//    usable slot (including zero-slot capacities such as size < stride).
//  * Not thread-safe; not copyable or movable (MEM-003).
#pragma once

#include "Allocator.hpp"
#include <cstddef>
#include <vector>

namespace Engine {
    class PoolAllocator : public Allocator {
    public:
        PoolAllocator(std::size_t objectSize, std::size_t objectAlignment, std::size_t size);
        ~PoolAllocator() override;

        void* Allocate() { return Allocate(m_ObjectSize, m_Alignment); }
        void* Allocate(std::size_t size,
                       std::size_t alignment = alignof(std::max_align_t)) override;
        void Deallocate(void* ptr) noexcept override;
        void Clear() noexcept override;

        // Occupancy metadata (bounded: one byte per slot; included in benchmarks).
        std::size_t GetSlotStride() const { return m_Stride; }
        std::size_t GetSlotCount() const { return m_SlotCount; }
        std::size_t GetOutstandingCount() const { return m_Outstanding; }

    private:
        void RebuildFreeList() noexcept;

        std::vector<unsigned char> m_Occupied;
        std::size_t m_ObjectSize = 0;
        std::size_t m_Alignment = 0;
        unsigned char* m_Start = nullptr;
        void** m_FreeList = nullptr;   // Head; nullptr when exhausted.
        std::size_t m_Stride = 0;      // Rounded stride between slots.
        std::size_t m_SlotCount = 0;   // m_Size / m_Stride (>= 1 or ctor threw).
        std::size_t m_Outstanding = 0; // Slots currently allocated.
    };
}
