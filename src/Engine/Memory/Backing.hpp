#pragma once
#include <atomic>
#include <cstddef>
#include <cstdlib>
#include <new>
namespace Engine::MemoryDetail {
// Independent allocators may belong to separate threads. The diagnostic count
// is atomic. Install the test-only failure hook only while allocators are idle.
// The failure hook is installed
// only by the test seam (src/Engine/Testing/TestSeams.cpp), so the shipping
// library carries no failure-countdown variable or public test API.
using FailureHook = bool (*)() noexcept;
inline FailureHook backingFailureHook = nullptr;
inline std::atomic<std::size_t> liveBackings{0};

inline void *AllocateBacking(std::size_t size) {
    if (backingFailureHook != nullptr && backingFailureHook()) {
        throw std::bad_alloc();
    }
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
