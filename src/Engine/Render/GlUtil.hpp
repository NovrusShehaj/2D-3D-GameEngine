// GlUtil.hpp (internal)
// P06: contained GL error translation for resource creation and draw calls.
#pragma once

#include <cstdint>

namespace Engine::Render::Detail {

void ClearGlErrors() noexcept;

// Logs every pending GL error and returns true when at least one was found.
bool CheckGlError(const char *operation) noexcept;

// ENG-P1-007 (F10): Window marks its GL context live once the function table is
// loaded and dead immediately before the context is destroyed. Every GL wrapper
// checks this first and never calls GL without a live context: creation fails,
// and a release after the context is gone skips the delete (the driver already
// freed the object with the context) and is counted as orphaned.
void SetContextLive(bool live) noexcept;
bool IsContextLive() noexcept;
void NoteOrphanedRelease() noexcept;
std::uint64_t GetOrphanedReleaseCount() noexcept;

} // namespace Engine::Render::Detail
