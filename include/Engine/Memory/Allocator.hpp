// Allocator.hpp
#pragma once
#include <cstddef>

namespace Engine {
    class Allocator {
    public:
        Allocator(size_t size) : m_Size(size), m_Used(0), m_Peak(0) {}
        virtual ~Allocator() = default;

        virtual void* Allocate(size_t size, size_t alignment = alignof(std::max_align_t)) = 0;
        virtual void Deallocate(void* ptr) = 0;
        virtual void Clear() = 0;

        size_t GetUsed() const { return m_Used; }
        size_t GetPeak() const { return m_Peak; }

    protected:
        size_t m_Size;
        size_t m_Used;
        size_t m_Peak;
    };
}
