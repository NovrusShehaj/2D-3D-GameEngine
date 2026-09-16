// Allocator.hpp
//
// Base contract for engine allocators (MEM-001/MEM-002/MEM-003).
//
// Contract summary:
//  * Allocate() never throws; failure is reported by returning nullptr and
//    leaves the allocator's observable state (counters, capacity) unchanged.
//  * Deallocate(nullptr) is a documented no-op on every allocator.
//  * Allocators own their backing storage exclusively: copying and moving are
//    deleted. Ownership transfers must go through explicit user code.
//  * Allocators are NOT thread-safe; each instance belongs to one thread.
//  * Clear() invalidates every outstanding allocation from this allocator.
//    Callers must not destroy or touch objects after Clear(); object
//    destruction remains the caller's responsibility.
#pragma once

#include <cstddef>
#include <limits>

namespace Engine {
    namespace MemoryDetail {
        // Returns value rounded up to alignment; sets overflow=true when the
        // rounding would exceed SIZE_MAX. alignment must be a power of two.
        inline std::size_t AlignUp(std::size_t value, std::size_t alignment, bool& overflow) {
            overflow = false;
            const std::size_t mask = alignment - 1;
            if (value > (std::numeric_limits<std::size_t>::max() - mask)) {
                overflow = true;
                return value;
            }
            return (value + mask) & ~mask;
        }

        inline bool IsPowerOfTwo(std::size_t value) {
            return value != 0 && (value & (value - 1)) == 0;
        }
    }

    class Allocator {
    public:
        explicit Allocator(std::size_t size) : m_Size(size), m_Used(0), m_Peak(0) {}
        virtual ~Allocator() = default;

        // Noncopyable and nonmovable: allocators own raw storage (MEM-003).
        Allocator(const Allocator&) = delete;
        Allocator& operator=(const Allocator&) = delete;
        Allocator(Allocator&&) = delete;
        Allocator& operator=(Allocator&&) = delete;

        // Returns nullptr on failure (bad size/alignment/exhaustion).
        virtual void* Allocate(std::size_t size, std::size_t alignment = alignof(std::max_align_t)) = 0;

        // Linear: documented no-op. Pool: validates ownership; invalid frees
        // are ignored deterministically (see PoolAllocator).
        virtual void Deallocate(void* ptr) = 0;

        virtual void Clear() = 0;

        std::size_t GetSize() const { return m_Size; }
        std::size_t GetUsed() const { return m_Used; }
        std::size_t GetPeak() const { return m_Peak; }

    protected:
        std::size_t m_Size;
        std::size_t m_Used;
        std::size_t m_Peak;
    };
}
