// PoolAllocator.cpp
// MEM-001: validated construction, ownership-checked frees, shared free-list
// rebuild logic between constructor and Clear (no underflow paths).
#include "Engine/Memory/PoolAllocator.hpp"

#include <cstdint>
#include <algorithm>
#include <cstdlib>
#include "Backing.hpp"
#include <new>
#include <stdexcept>

namespace Engine {
    PoolAllocator::PoolAllocator(std::size_t objectSize,
                                 std::size_t objectAlignment,
                                 std::size_t size)
        : Allocator(size) {
        // MEM-001: validate everything before touching storage.
        if (objectSize == 0 || !MemoryDetail::IsPowerOfTwo(objectAlignment) ||
            objectAlignment > alignof(std::max_align_t)) {
            throw std::invalid_argument(
                "PoolAllocator: objectAlignment must be a power of two <= "
                "alignof(std::max_align_t)");
        }

        bool overflow = false;
        std::size_t base = objectSize > sizeof(void*) ? objectSize : sizeof(void*);
        const std::size_t stride =
            MemoryDetail::AlignUp(base, objectAlignment < alignof(void*) ? alignof(void*) : objectAlignment, overflow);
        if (overflow || stride == 0) {
            throw std::invalid_argument("PoolAllocator: stride computation overflow");
        }

        if (size < stride) {
            // Includes size == 0: cannot hold a single usable slot. Previously
            // this underflowed (numObjects - 1) and wrote out of bounds.
            throw std::invalid_argument(
                "PoolAllocator: capacity too small for a single slot");
        }

        m_ObjectSize = objectSize;
        m_Alignment = objectAlignment;
        m_Stride = stride;
        m_SlotCount = size / stride; // >= 1 by the check above.
        m_Outstanding = 0;

        m_Occupied.resize(m_SlotCount, 0);
        m_Start = static_cast<unsigned char*>(MemoryDetail::AllocateBacking(size));
        if (m_Start == nullptr) {
            throw std::bad_alloc(); // Reported in every build mode (was assert-only).
        }

        // Slots begin at m_Start, which is max_align_t-aligned by malloc, and
        // stride is a multiple of objectAlignment, so every slot is aligned.
        RebuildFreeList();
    }

    PoolAllocator::~PoolAllocator() {
        MemoryDetail::FreeBacking(m_Start);
        m_Start = nullptr;
        m_FreeList = nullptr;
    }

    void PoolAllocator::RebuildFreeList() noexcept {
        // Shared by constructor and Clear(); slot count is always >= 1 here.
        std::fill(m_Occupied.begin(), m_Occupied.end(), 0);
        m_FreeList = reinterpret_cast<void**>(m_Start);
        for (std::size_t i = 0; i < m_SlotCount; ++i) {
            void** curr = reinterpret_cast<void**>(m_Start + i * m_Stride);
            *curr = (i + 1 < m_SlotCount)
                        ? reinterpret_cast<void*>(m_Start + (i + 1) * m_Stride)
                        : nullptr;
        }
    }

    void* PoolAllocator::Allocate(std::size_t size, std::size_t alignment) {
        if (size == 0 || size > m_ObjectSize || !MemoryDetail::IsPowerOfTwo(alignment) ||
            alignment > m_Alignment) return nullptr;
        if (m_FreeList == nullptr) {
            return nullptr; // Exhausted: deterministic failure, state unchanged.
        }
        void* slot = m_FreeList;
        m_FreeList = reinterpret_cast<void**>(*m_FreeList);
        m_Occupied[static_cast<std::size_t>(static_cast<unsigned char*>(slot) - m_Start) / m_Stride] = 1;
        ++m_Outstanding;

        m_Used = m_Outstanding * m_Stride;
        if (m_Used > m_Peak) {
            m_Peak = m_Used;
        }
        return slot;
    }

    void PoolAllocator::Deallocate(void* ptr) noexcept {
        if (ptr == nullptr) {
            return; // Documented no-op.
        }

        // MEM-001: validate the pointer is an outstanding slot boundary of
        // this pool. Foreign/interior/double frees are deterministic no-ops;
        // we never write through a pointer that fails the check.
        const std::uintptr_t start = reinterpret_cast<std::uintptr_t>(m_Start);
        const std::uintptr_t p = reinterpret_cast<std::uintptr_t>(ptr);
        if (p < start) {
            return;
        }
        const std::uintptr_t off = p - start;
        if (off % m_Stride != 0) {
            return; // Interior or misaligned pointer.
        }
        const std::size_t index = off / m_Stride;
        if (index >= m_SlotCount) {
            return; // Past the end: not ours.
        }

        if (!m_Occupied[index]) return;
        m_Occupied[index] = 0;

        *reinterpret_cast<void**>(ptr) = m_FreeList;
        m_FreeList = reinterpret_cast<void**>(ptr);
        --m_Outstanding;
        m_Used = m_Outstanding * m_Stride;
    }

    void PoolAllocator::Clear() noexcept {
        RebuildFreeList(); // Slot count >= 1; no underflow (was numObjects - 1).
        m_Outstanding = 0;
        m_Used = 0;
        // GetPeak() intentionally survives Clear().
    }
}
