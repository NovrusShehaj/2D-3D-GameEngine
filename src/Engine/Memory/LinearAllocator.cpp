// LinearAllocator.cpp
#include "Engine/Memory/LinearAllocator.hpp"
#include <cstdlib>
#include <cassert>
#include <algorithm>

namespace Engine {
    LinearAllocator::LinearAllocator(size_t size) : Allocator(size) {
        m_Start = std::malloc(size);
        assert(m_Start && "LinearAllocator malloc failed");
    }

    LinearAllocator::~LinearAllocator() {
        std::free(m_Start);
    }

    void* LinearAllocator::Allocate(size_t size, size_t alignment) {
        size_t current = reinterpret_cast<size_t>(m_Start) + m_Offset;
        size_t offset = (alignment - (current % alignment)) % alignment;

        if (m_Offset + offset + size > m_Size) return nullptr;

        void* ptr = reinterpret_cast<void*>(reinterpret_cast<size_t>(m_Start) + m_Offset + offset);
        m_Offset += offset + size;
        m_Used = m_Offset;
        m_Peak = std::max(m_Peak, m_Used);
        return ptr;
    }

    void LinearAllocator::Clear() {
        m_Offset = 0;
        m_Used = 0;
    }
}
