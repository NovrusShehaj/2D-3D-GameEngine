// GlUtil.cpp
// P06: every resource boundary checks GL errors and logs the failing operation.
#include "GlUtil.hpp"

#include "Engine/Core/Log.hpp"

#include <glad/gl.h>

#include <atomic>

namespace Engine::Render::Detail {
namespace {
std::atomic<bool> s_ContextLive{false};
std::atomic<std::uint64_t> s_OrphanedReleases{0};
} // namespace

void SetContextLive(bool live) noexcept { s_ContextLive.store(live, std::memory_order_relaxed); }

bool IsContextLive() noexcept { return s_ContextLive.load(std::memory_order_relaxed); }

void NoteOrphanedRelease() noexcept {
    s_OrphanedReleases.fetch_add(1, std::memory_order_relaxed);
    Log::Error("[render] a GPU object was released after its GL context was destroyed; "
               "release GPU objects before the window (see RenderDevice.hpp)");
}

std::uint64_t GetOrphanedReleaseCount() noexcept {
    return s_OrphanedReleases.load(std::memory_order_relaxed);
}

void ClearGlErrors() noexcept {
    if (!IsContextLive()) {
        return;
    }
    // Bound the loop so a driver bug cannot hang the main thread here.
    for (int i = 0; i < 64; ++i) {
        if (glGetError() == GL_NO_ERROR) {
            return;
        }
    }
}

bool CheckGlError(const char *operation) noexcept {
    if (!IsContextLive()) {
        Log::Error("[render] ", operation != nullptr ? operation : "GL operation",
                   " attempted without a live GL context");
        return true;
    }
    bool found = false;
    for (int i = 0; i < 64; ++i) {
        const GLenum error = glGetError();
        if (error == GL_NO_ERROR) {
            break;
        }
        found = true;
        Log::Error("[render] GL error ", static_cast<unsigned int>(error), " during ",
                   operation != nullptr ? operation : "unknown operation");
    }
    return found;
}

} // namespace Engine::Render::Detail
