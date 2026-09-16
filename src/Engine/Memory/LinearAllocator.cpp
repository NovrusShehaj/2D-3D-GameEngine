// LinearAllocator.cpp
// MEM-002: checked arithmetic, validated alignment, Release-safe failure.
#include "Engine/Memory/LinearAllocator.hpp"

#include <cstdlib>
#include "Backing.hpp"
#include <cstdint>
#include <new>

namespace Engine {
    LinearAllocator::LinearAllocator(std::size_t size) : Allocator(size) {
        if (size == 0) {
            m_Start = nullptr; // Valid but always exhausted.
            return;
        }
        m_Start = static_cast<unsigned char*>(MemoryDetail::AllocateBacking(size));
        if (m_Start == nullptr) {
            throw std::bad_alloc(); // Reported in every build mode.
        }
    }

    LinearAllocator::~LinearAllocator() {
        MemoryDetail::FreeBacking(m_Start);
        m_Start = nullptr;
    }

    void* LinearAllocator::Allocate(std::size_t size, std::size_t alignment) {
        if (size == 0 || !MemoryDetail::IsPowerOfTwo(alignment) || m_Start == nullptr) {
            return nullptr;
        }

        const auto address = reinterpret_cast<std::uintptr_t>(m_Start + m_Offset);
        const std::size_t padding = (alignment - (address & (alignment - 1))) & (alignment - 1);
        const std::size_t remaining = m_Size - m_Offset;
        if (padding > remaining || size > remaining - padding) return nullptr;
        const std::size_t alignedOffset = m_Offset + padding;

        void* ptr = m_Start + alignedOffset;
        m_Offset = alignedOffset + size; // Fits by the checks above.
        m_Used = m_Offset;
        if (m_Used > m_Peak) {
            m_Peak = m_Used;
        }
        return ptr;
    }

    void LinearAllocator::Deallocate(void*) noexcept {
        // Documented no-op: linear storage is reclaimed by Clear() only.
    }

    void LinearAllocator::Clear() noexcept {
        m_Offset = 0;
        m_Used = 0;
    }
}
