// PoolAllocator.cpp
#include "Engine/Memory/PoolAllocator.hpp"
#include <cstdlib>
#include <cassert>
#include <cstring>
#include <algorithm>

namespace Engine {
    PoolAllocator::PoolAllocator(size_t objectSize, size_t objectAlignment, size_t size)
        : Allocator(size), m_ObjectSize(std::max(objectSize, sizeof(void*))) {
        m_Start = std::malloc(size);
        assert(m_Start);

        size_t numObjects = size / m_ObjectSize;
        m_FreeList = reinterpret_cast<void**>(m_Start);
        for (size_t i = 0; i < numObjects - 1; ++i) {
            void* curr = reinterpret_cast<char*>(m_Start) + i * m_ObjectSize;
            void* next = reinterpret_cast<char*>(m_Start) + (i + 1) * m_ObjectSize;
            *reinterpret_cast<void**>(curr) = next;
        }

        void* last = reinterpret_cast<char*>(m_Start) + (numObjects - 1) * m_ObjectSize;
        *reinterpret_cast<void**>(last) = nullptr;
    }

    PoolAllocator::~PoolAllocator() {
        std::free(m_Start);
    }

    void* PoolAllocator::Allocate(size_t size, size_t alignment) {
        if (!m_FreeList) return nullptr;
        void* p = m_FreeList;
        m_FreeList = reinterpret_cast<void**>(*m_FreeList);
        m_Used += m_ObjectSize;
        m_Peak = std::max(m_Peak, m_Used);
        return p;
    }

    void PoolAllocator::Deallocate(void* ptr) {
        *reinterpret_cast<void**>(ptr) = m_FreeList;
        m_FreeList = reinterpret_cast<void**>(ptr);
        m_Used -= m_ObjectSize;
    }

    void PoolAllocator::Clear() {
        size_t numObjects = m_Size / m_ObjectSize;
        for (size_t i = 0; i < numObjects - 1; ++i) {
            void* curr = reinterpret_cast<char*>(m_Start) + i * m_ObjectSize;
            void* next = reinterpret_cast<char*>(m_Start) + (i + 1) * m_ObjectSize;
            *reinterpret_cast<void**>(curr) = next;
        }

        void* last = reinterpret_cast<char*>(m_Start) + (numObjects - 1) * m_ObjectSize;
        *reinterpret_cast<void**>(last) = nullptr;

        m_FreeList = reinterpret_cast<void**>(m_Start);
        m_Used = 0;
    }
}
