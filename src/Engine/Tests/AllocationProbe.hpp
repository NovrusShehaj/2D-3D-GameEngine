#pragma once
#include <atomic>
#include <cstddef>
// MSVC's checked iterators (_ITERATOR_DEBUG_LEVEL, on in Debug builds) allocate
// a proxy inside noexcept container constructors and moves, so an injected
// failure there is std::terminate in the standard library, not a std::bad_alloc
// the engine could roll back. Tests that fail every allocation in turn are
// compiled out in that configuration only; MSVC Release, GCC and Clang run them.
#if defined(_ITERATOR_DEBUG_LEVEL)
#if _ITERATOR_DEBUG_LEVEL != 0
#define ENGINE_STL_ALLOCATES_IN_NOEXCEPT 1
#endif
#endif

// Atomic so tests that allocate from several threads (P19 log history) do not
// race on the counters; fault injection itself is only used single-threaded.
namespace Probe {
extern std::atomic<int> failAfter;
extern std::atomic<std::size_t> allocations;
} // namespace Probe
