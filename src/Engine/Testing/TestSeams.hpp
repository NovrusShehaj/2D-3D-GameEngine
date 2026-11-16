// TestSeams.hpp
// P03: private test-only seams. This header is compiled into test targets
// only; it is not installed and is not part of the public engine API.
#pragma once

namespace Engine {
class LinearAllocator;
class PoolAllocator;

namespace Testing {

// Ownership transfers to the service. Rejects null or already-initialized
// state transactionally.
bool InitMemoryForTesting(LinearAllocator *linear, PoolAllocator *pool);

// Installs a native-backing failure countdown for the next allocation.
// Negative values disable the hook. The countdown and hook implementation
// live in the test target, not the shipping library.
void SetBackingFailureCountdown(int count) noexcept;
void ResetBackingFailureCountdown() noexcept;

} // namespace Testing
} // namespace Engine
