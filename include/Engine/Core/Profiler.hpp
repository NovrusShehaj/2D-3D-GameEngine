// Profiler.hpp
//
// P19: lightweight CPU scope timing for the developer overlay and frame
// diagnostics. Always compiled (it has no third-party dependency) and cheap
// enough to leave in shipping builds.
//
// Contract:
//  * Main-thread only. Scopes are keyed by the address of a string literal, so
//    pass literals (ENGINE_PROFILE_SCOPE("Physics")); the same literal from two
//    places is one entry.
//  * Application calls BeginFrame() at the start of every frame. It publishes
//    the previous frame's totals (GetLastFrame) and starts a new frame. Nested
//    scopes are timed inclusively, and each entry records its nesting depth.
//  * Capacity is fixed (kMaxScopes distinct names per frame); further names are
//    dropped and counted in GetDroppedScopes(). No allocation after the first
//    frame. Disabled profiling (SetEnabled(false)) makes scopes free no-ops.
#pragma once

#include <array>
#include <chrono>
#include <cstddef>
#include <cstdint>

namespace Engine::Profiler {

struct ScopeStats {
    const char *name = nullptr;
    double milliseconds = 0.0; // inclusive time this frame
    std::uint32_t calls = 0;
    std::uint32_t depth = 0; // nesting depth at first entry this frame
};

inline constexpr std::size_t kMaxScopes = 64;

struct FrameProfile {
    std::array<ScopeStats, kMaxScopes> scopes{};
    std::size_t count = 0;
    std::uint64_t frameIndex = 0;
    double frameMilliseconds = 0.0; // BeginFrame to BeginFrame
};

void SetEnabled(bool enabled) noexcept;
bool IsEnabled() noexcept;

void BeginFrame() noexcept;
const FrameProfile &GetLastFrame() noexcept;
std::uint64_t GetDroppedScopes() noexcept;
void Reset() noexcept; // clears both frames and counters (tests)

// Low-level API used by Scope; returns a slot index or -1 when not recorded.
// A scope left after the frame it entered has ended adds no time.
int Enter(const char *name) noexcept;
std::uint64_t CurrentFrameIndex() noexcept;
void Leave(int slot, std::uint64_t frameIndex,
           std::chrono::steady_clock::time_point start) noexcept;

class Scope {
  public:
    explicit Scope(const char *name) noexcept
        : m_Slot(Enter(name)), m_Frame(CurrentFrameIndex()),
          m_Start(m_Slot >= 0 ? std::chrono::steady_clock::now()
                              : std::chrono::steady_clock::time_point{}) {}
    ~Scope() {
        if (m_Slot >= 0) {
            Leave(m_Slot, m_Frame, m_Start);
        }
    }
    Scope(const Scope &) = delete;
    Scope &operator=(const Scope &) = delete;

  private:
    int m_Slot;
    std::uint64_t m_Frame;
    std::chrono::steady_clock::time_point m_Start;
};

} // namespace Engine::Profiler

#define ENGINE_PROFILE_CONCAT_INNER(a, b) a##b
#define ENGINE_PROFILE_CONCAT(a, b) ENGINE_PROFILE_CONCAT_INNER(a, b)
#define ENGINE_PROFILE_SCOPE(name)                                                                 \
    ::Engine::Profiler::Scope ENGINE_PROFILE_CONCAT(engineProfileScope, __LINE__)(name)
