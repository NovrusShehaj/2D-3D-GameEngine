// AtomicFileDetail.hpp
//
// P12: private failure seam for WriteFileAtomic. The hook is installed only by
// the test seam (src/Engine/Testing/TestSeams.cpp); the shipping library never
// sets it, so production writes take the normal path.
#pragma once

namespace Engine::GameplayDetail {

enum class AtomicWriteStage {
    TempWritten,  // temp file written and flushed; backup and rename not done
    BackupWritten // backup copied; rename not done
};

// Returns true to fail the write at `stage`. Setting `simulateCrash` leaves the
// temp file on disk, as if the process died, instead of cleaning it up.
using AtomicWriteHook = bool (*)(AtomicWriteStage stage, bool &simulateCrash) noexcept;
inline AtomicWriteHook atomicWriteFailureHook = nullptr;

} // namespace Engine::GameplayDetail
