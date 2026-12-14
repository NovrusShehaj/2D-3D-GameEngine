// AtomicFileDetail.hpp
//
// P12: private failure seam for WriteFileAtomic and SaveFile::Write. The hook
// is installed only by the test seam (src/Engine/Testing/TestSeams.cpp); the
// shipping library never sets it, so production writes take the normal path.
//
// ENG-P0-002: the stages cover every durable step of a save so a test can
// interrupt (or "crash") after each one and prove that at least one readable
// generation survives.
#pragma once

namespace Engine::GameplayDetail {

enum class AtomicWriteStage {
    TempWritten = 0,    // temp file written, synced and verified; backup and rename not done
    BackupWritten = 1,  // the previous primary was committed as <path>.bak; rename not done
    BackupStaged = 2,   // <path>.bak.tmp written and synced; not yet renamed over <path>.bak
    TempShortWrite = 3, // the temp write itself fails part-way (disk full); temp is truncated
    DirectorySync = 4   // the final directory sync fails after the rename
};

// Returns true to fail the write at `stage`. Setting `simulateCrash` leaves any
// staged file on disk, as if the process died, instead of cleaning it up.
using AtomicWriteHook = bool (*)(AtomicWriteStage stage, bool &simulateCrash) noexcept;
inline AtomicWriteHook atomicWriteFailureHook = nullptr;

} // namespace Engine::GameplayDetail
