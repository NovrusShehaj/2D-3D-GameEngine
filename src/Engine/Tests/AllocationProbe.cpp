#include "AllocationProbe.hpp"

#include <cstdlib>
#include <new>
#if defined(_WIN32)
#include <malloc.h>
#endif

namespace Probe {
std::atomic<int> failAfter{-1};
std::atomic<std::size_t> allocations{0};
} // namespace Probe

namespace {
// Every replaceable operator new form routes through these two functions so
// that allocation and deallocation families always match. Leaving a form
// unimplemented lets the default implementation pair with the replaced
// deletes (malloc/free vs. new/delete), which AddressSanitizer reports as
// alloc-dealloc-mismatch; std::get_temporary_buffer uses the nothrow form.
void *AcquireRaw(std::size_t size) noexcept {
    if (Probe::failAfter == 0) {
        Probe::failAfter = -1;
        return nullptr;
    }
    if (Probe::failAfter > 0) {
        --Probe::failAfter;
    }
    void *p = std::malloc(size == 0 ? 1 : size);
    if (p != nullptr) {
        ++Probe::allocations;
    }
    return p;
}

void *AcquireRawAligned(std::size_t size, std::size_t alignment) noexcept {
    if (Probe::failAfter == 0) {
        Probe::failAfter = -1;
        return nullptr;
    }
    if (Probe::failAfter > 0) {
        --Probe::failAfter;
    }
    if (alignment < sizeof(void *)) {
        alignment = sizeof(void *);
    }
    void *p = nullptr;
#if defined(_WIN32)
    // Windows has no posix_memalign; ReleaseAligned pairs this with
    // _aligned_free, which std::free must not replace.
    p = ::_aligned_malloc(size == 0 ? 1 : size, alignment);
    if (p == nullptr) {
        return nullptr;
    }
#else
    // posix_memalign storage is released with std::free, matching the
    // deallocation path below.
    if (::posix_memalign(&p, alignment, size == 0 ? 1 : size) != 0) {
        return nullptr;
    }
#endif
    ++Probe::allocations;
    return p;
}

void ReleaseAligned(void *p, std::size_t /*size*/, std::size_t /*alignment*/) noexcept {
#if defined(_WIN32)
    ::_aligned_free(p);
#else
    std::free(p);
#endif
}
} // namespace

void *operator new(std::size_t size) {
    void *p = AcquireRaw(size);
    if (p == nullptr) {
        throw std::bad_alloc();
    }
    return p;
}

void *operator new[](std::size_t size) { return ::operator new(size); }

void *operator new(std::size_t size, const std::nothrow_t &) noexcept { return AcquireRaw(size); }

void *operator new[](std::size_t size, const std::nothrow_t &) noexcept { return AcquireRaw(size); }

void *operator new(std::size_t size, std::align_val_t alignment) {
    void *p = AcquireRawAligned(size, static_cast<std::size_t>(alignment));
    if (p == nullptr) {
        throw std::bad_alloc();
    }
    return p;
}

void *operator new[](std::size_t size, std::align_val_t alignment) {
    return ::operator new(size, alignment);
}

void *operator new(std::size_t size, std::align_val_t alignment, const std::nothrow_t &) noexcept {
    return AcquireRawAligned(size, static_cast<std::size_t>(alignment));
}

void *operator new[](std::size_t size, std::align_val_t alignment,
                     const std::nothrow_t &) noexcept {
    return AcquireRawAligned(size, static_cast<std::size_t>(alignment));
}

void operator delete(void *p) noexcept { std::free(p); }

void operator delete[](void *p) noexcept { std::free(p); }

void operator delete(void *p, std::size_t) noexcept { std::free(p); }

void operator delete[](void *p, std::size_t) noexcept { std::free(p); }

void operator delete(void *p, const std::nothrow_t &) noexcept { std::free(p); }

void operator delete[](void *p, const std::nothrow_t &) noexcept { std::free(p); }

void operator delete(void *p, std::align_val_t alignment) noexcept {
    ReleaseAligned(p, 0, static_cast<std::size_t>(alignment));
}

void operator delete[](void *p, std::align_val_t alignment) noexcept {
    ReleaseAligned(p, 0, static_cast<std::size_t>(alignment));
}

void operator delete(void *p, std::size_t size, std::align_val_t alignment) noexcept {
    ReleaseAligned(p, size, static_cast<std::size_t>(alignment));
}

void operator delete[](void *p, std::size_t size, std::align_val_t alignment) noexcept {
    ReleaseAligned(p, size, static_cast<std::size_t>(alignment));
}

void operator delete(void *p, std::align_val_t alignment, const std::nothrow_t &) noexcept {
    ReleaseAligned(p, 0, static_cast<std::size_t>(alignment));
}

void operator delete[](void *p, std::align_val_t alignment, const std::nothrow_t &) noexcept {
    ReleaseAligned(p, 0, static_cast<std::size_t>(alignment));
}
