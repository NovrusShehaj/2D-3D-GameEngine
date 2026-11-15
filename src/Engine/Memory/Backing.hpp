#pragma once
#include <cstddef>
#include <cstdlib>
#include <new>
namespace Engine::MemoryDetail {
// Internal deterministic allocation seam; main-thread only, disabled by default.
inline int backingFailureCountdown = -1;
inline std::size_t liveBackings = 0;
inline void *AllocateBacking(std::size_t size) {
    if (backingFailureCountdown == 0) {
        backingFailureCountdown = -1;
        throw std::bad_alloc();
    }
    if (backingFailureCountdown > 0)
        --backingFailureCountdown;
    void *result = std::malloc(size);
    if (!result)
        throw std::bad_alloc();
    ++liveBackings;
    return result;
}
inline void FreeBacking(void *ptr) noexcept {
    if (ptr) {
        --liveBackings;
        std::free(ptr);
    }
}
} // namespace Engine::MemoryDetail
