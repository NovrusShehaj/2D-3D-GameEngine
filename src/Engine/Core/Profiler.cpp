// Profiler.cpp
// P19: fixed-capacity per-frame CPU scope accumulation.
#include "Engine/Core/Profiler.hpp"

namespace Engine::Profiler {
namespace {

struct State {
    FrameProfile current;
    FrameProfile last;
    std::uint32_t depth = 0;
    std::uint64_t dropped = 0;
    bool enabled = true;
    bool started = false;
    std::chrono::steady_clock::time_point frameStart{};
};

State &Data() noexcept {
    static State state;
    return state;
}

} // namespace

void SetEnabled(bool enabled) noexcept { Data().enabled = enabled; }
bool IsEnabled() noexcept { return Data().enabled; }

void BeginFrame() noexcept {
    State &state = Data();
    const auto now = std::chrono::steady_clock::now();
    if (state.started) {
        state.current.frameMilliseconds =
            std::chrono::duration<double, std::milli>(now - state.frameStart).count();
        state.last = state.current;
    }
    const std::uint64_t next = state.current.frameIndex + 1;
    state.current = FrameProfile{};
    state.current.frameIndex = next;
    state.depth = 0;
    state.frameStart = now;
    state.started = true;
}

const FrameProfile &GetLastFrame() noexcept { return Data().last; }
std::uint64_t GetDroppedScopes() noexcept { return Data().dropped; }

void Reset() noexcept { Data() = State{}; }

int Enter(const char *name) noexcept {
    State &state = Data();
    if (!state.enabled || name == nullptr) {
        return -1;
    }
    FrameProfile &frame = state.current;
    std::size_t slot = frame.count;
    for (std::size_t i = 0; i < frame.count; ++i) {
        if (frame.scopes[i].name == name) {
            slot = i;
            break;
        }
    }
    if (slot == frame.count) {
        if (frame.count >= kMaxScopes) {
            ++state.dropped;
            return -1;
        }
        frame.scopes[slot] = ScopeStats{name, 0.0, 0, state.depth};
        ++frame.count;
    }
    ++frame.scopes[slot].calls;
    ++state.depth;
    return static_cast<int>(slot);
}

std::uint64_t CurrentFrameIndex() noexcept { return Data().current.frameIndex; }

void Leave(int slot, std::uint64_t frameIndex,
           std::chrono::steady_clock::time_point start) noexcept {
    State &state = Data();
    if (frameIndex != state.current.frameIndex) {
        return; // the frame ended (BeginFrame reset depth) while this scope was open
    }
    if (state.depth > 0) {
        --state.depth;
    }
    if (slot < 0 || static_cast<std::size_t>(slot) >= state.current.count) {
        return;
    }
    state.current.scopes[static_cast<std::size_t>(slot)].milliseconds +=
        std::chrono::duration<double, std::milli>(std::chrono::steady_clock::now() - start).count();
}

} // namespace Engine::Profiler
