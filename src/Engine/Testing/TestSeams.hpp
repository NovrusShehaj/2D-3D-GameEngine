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

// P12: fail the next WriteFileAtomic at a stage before the final rename.
// stage 0 = after the temp file is written, 1 = after the backup copy.
// crash=true leaves the temp file behind as if the process died. One-shot.
void FailNextAtomicWrite(int stage, bool crash) noexcept;
void ResetAtomicWriteFailure() noexcept;

} // namespace Testing
} // namespace Engine
