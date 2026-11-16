// TestSeams.cpp
// P03: test-only access to private service state and deterministic native
// backing failures. Compiled only into test targets with ENGINE_TESTING.
#include "Engine/Testing/TestSeams.hpp"

#include "Engine/Core/Log.hpp"
#include "Engine/Gameplay/AtomicFileDetail.hpp"
#include "Engine/Memory/Backing.hpp"
#include "Engine/Memory/Memory.hpp"

namespace Engine {

struct MemoryTestAccess {
    static bool InitForTesting(LinearAllocator *linear, PoolAllocator *pool) {
        if (Memory::s_Initialized) {
            delete linear;
            delete pool;
            Log::Error("Memory test initialization called while already initialized; rejected");
            return false;
        }
        if (linear == nullptr || pool == nullptr) {
            delete linear;
            delete pool;
            return false;
        }
        Memory::s_LinearAllocator.reset(linear);
        Memory::s_PoolAllocator.reset(pool);
        Memory::s_Initialized = true;
        return true;
    }
};

namespace {
int s_BackingFailureCountdown = -1;

bool ShouldFailBacking() noexcept {
    if (s_BackingFailureCountdown == 0) {
        s_BackingFailureCountdown = -1;
        return true;
    }
    if (s_BackingFailureCountdown > 0) {
        --s_BackingFailureCountdown;
    }
    return false;
}
int s_AtomicFailureStage = -1;
bool s_AtomicFailureCrash = false;

bool ShouldFailAtomicWrite(GameplayDetail::AtomicWriteStage stage, bool &simulateCrash) noexcept {
    if (s_AtomicFailureStage != static_cast<int>(stage)) {
        return false;
    }
    simulateCrash = s_AtomicFailureCrash;
    s_AtomicFailureStage = -1;
    GameplayDetail::atomicWriteFailureHook = nullptr;
    return true;
}
} // namespace

namespace Testing {

void FailNextAtomicWrite(int stage, bool crash) noexcept {
    s_AtomicFailureStage = stage;
    s_AtomicFailureCrash = crash;
    GameplayDetail::atomicWriteFailureHook = stage >= 0 ? &ShouldFailAtomicWrite : nullptr;
}

void ResetAtomicWriteFailure() noexcept { FailNextAtomicWrite(-1, false); }


bool InitMemoryForTesting(LinearAllocator *linear, PoolAllocator *pool) {
    return MemoryTestAccess::InitForTesting(linear, pool);
}

void SetBackingFailureCountdown(int count) noexcept {
    s_BackingFailureCountdown = count;
    MemoryDetail::backingFailureHook = count >= 0 ? &ShouldFailBacking : nullptr;
}

void ResetBackingFailureCountdown() noexcept { SetBackingFailureCountdown(-1); }

} // namespace Testing
} // namespace Engine
