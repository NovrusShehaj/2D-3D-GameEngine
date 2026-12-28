// Application.hpp
//
// Engine foundation application (LIFE-001/TIME-001/PLAT-001/P05).
//
// Ownership and lifetime contract (LIFE-001):
//  * An Application exclusively owns its Window, its InputSystem, and the
//    Memory service for its lifetime. Exactly one Application may be alive per
//    process (platform global state; enforced).
//  * Construction is exception-safe: a failure at any acquisition point
//    releases everything acquired before it and rethrows.
//  * Run() executes Initialize -> loop(ProcessInput/FixedUpdate/Update/Render)
//    -> Shutdown. Input borrows end when Run() returns.
//  * ENG-P1-007 (F10): the window, its GL context, and the Memory service are
//    released by the destructor, never by Run(). C++ destroys the derived
//    class's members before ~Application runs, so a derived application's
//    RAII GPU objects and pool allocations are always released while the
//    context and allocators exist, including when Initialize throws. The
//    destructor never calls user hooks. One Window (and GL context) may be
//    live per process; a second Window::Create fails.
//  * User hook exceptions: Run() guarantees Shutdown() runs after Initialize
//    succeeded, that native teardown always completes, and that the first
//    exception is rethrown to the caller after cleanup.
//
// Timing contract (TIME-001/P04):
//  * The delta-time baseline is sampled immediately before the loop starts, so
//    the first frame does not include initialization/test time.
//  * Deltas are finite and nonnegative and capped at kMaxDeltaTime (0.25 s).
//  * FixedUpdate(fixedDt) runs from an accumulator at fixedUpdateRate (default
//    60 Hz). At most maxCatchUpSteps steps run per frame; excess time is
//    dropped and reported by GetFrameTiming(). Update(dt) remains the
//    variable-step hook. GetInterpolationAlpha() returns the accumulator
//    remainder in [0, 1).
//  * ENG-P1-008 (F12): the due step count is computed once per frame as
//    floor(accumulator / fixedDt + kTickTolerance) and subtracted in one step,
//    so accumulated floating error never defers a tick at an exact boundary
//    (frames of exactly fixedDt always run one step). kTickTolerance (1e-6 of
//    a step) is the tolerated remainder: time within it of a boundary counts
//    as reaching the boundary.
//  * Timing parameters are bounded: fixedUpdateRate and frameLimitRate in
//    [1, 10000] Hz, maxCatchUpSteps in [1, 1000].
//  * Minimized or unfocused-paused frames wait for events instead of spinning.
//    ENG-P1-008 (F12): input edges delivered while waiting are kept and seen
//    by the next active frame's ProcessInput exactly once (the frame after a
//    wait does not clear them). With vsync disabled, frameLimiter can pace
//    active frames.
//
// Platform contract (PLAT-001/P05):
//  * The public API contains no platform or graphics headers. Window owns the
//    native window, context, event queue, and content scale.
//  * Application drains Window::TakeEvents() each frame and delivers events
//    through OnWindowEvent(). Code that owns a Window directly may call
//    TakeEvents() itself.
#pragma once

#include <cstddef>
#include <cstdint>
#include <memory>
#include <stdexcept>
#include <string>

#include "Engine/Core/SimulationHost.hpp"
#include "Engine/Input/InputSystem.hpp"
#include "Engine/Memory/Memory.hpp"
#include "Engine/Platform/Window.hpp"

namespace Engine {

struct Config {
    std::string title = "Game Engine";
    std::size_t width = 1280;
    std::size_t height = 720;
    bool vsync = true;
    bool diagnostics = false; // Optional startup version/context report.
    bool fullscreen = false;
    int contextMajor = 3;
    int contextMinor = 3;
    bool createOpenGLContext = true;
    bool pauseWhenUnfocused = false;
    MemoryConfig memory;

    // P04/ENG-P1-008 timing. Rates must be finite and in [1, 10000] Hz;
    // maxCatchUpSteps must be in [1, 1000].
    double fixedUpdateRate = 60.0;
    std::size_t maxCatchUpSteps = 8;
    bool frameLimiter = false;
    double frameLimitRate = 60.0;
};

// ENG-P1-008: per-run timing telemetry.
struct FrameTiming {
    std::uint64_t fixedSteps = 0;   // FixedUpdate calls
    std::uint64_t droppedSteps = 0; // whole steps discarded by the catch-up cap
    double droppedSeconds = 0.0;    // simulation time discarded by the cap
    std::uint64_t idleWaits = 0;    // paused/minimized frames that waited
    std::uint64_t activeFrames = 0; // frames that ran ProcessInput
};

class Application {
  public:
    static constexpr float kMaxDeltaTime = SimulationHost::kMaxDeltaTime;
    static constexpr double kTickTolerance = SimulationHost::kTickTolerance;
    static constexpr double kMinRate = SimulationHost::kMinRate;
    static constexpr double kMaxRate = SimulationHost::kMaxRate;
    static constexpr std::size_t kMaxCatchUpLimit = SimulationHost::kMaxCatchUpLimit;

    explicit Application(const Config &config);
    virtual ~Application();

    Application(const Application &) = delete;
    Application &operator=(const Application &) = delete;

    // Runs Initialize -> fixed/variable frame loop -> Shutdown exactly once.
    void Run();

    // Hooks for derived applications.
    virtual void Initialize() {}
    // P12: once per active frame, after input/window events are processed and
    // before this frame's FixedUpdate steps. Evaluate action maps here so fixed
    // ticks see this frame's input without an extra frame of latency. Not
    // called on paused/minimized frames or after a close request.
    virtual void ProcessInput(float) {}
    virtual void FixedUpdate(float) {}
    virtual void Update(float) {}
    // Render hooks own viewport setup through RenderDevice or SpriteBatch.
    virtual void Render() {}
    virtual void Shutdown() {}

    // P05: window events drained by the loop, in arrival order. Focus loss has
    // already reset InputSystem synchronously when this hook runs.
    virtual void OnWindowEvent(const WindowEvent &) {}

    Window &GetWindow() noexcept { return m_Window; }
    const Window &GetWindow() const noexcept { return m_Window; }
    double GetTime() const noexcept;
    float GetDeltaTime() const noexcept { return m_LastDeltaTime; }
    float GetInterpolationAlpha() const noexcept { return m_InterpolationAlpha; }
    const FrameTiming &GetFrameTiming() const noexcept { return m_Timing; }

    std::size_t GetWidth() const noexcept { return m_Window.GetWidth(); }
    std::size_t GetHeight() const noexcept { return m_Window.GetHeight(); }
    std::size_t GetFramebufferWidth() const noexcept { return m_Window.GetFramebufferWidth(); }
    std::size_t GetFramebufferHeight() const noexcept { return m_Window.GetFramebufferHeight(); }

    InputSystem &GetInputSystem() {
        if (!m_InputSystem)
            throw std::logic_error("Input unavailable after Run");
        return *m_InputSystem;
    }
    const InputSystem &GetInputSystem() const {
        if (!m_InputSystem)
            throw std::logic_error("Input unavailable after Run");
        return *m_InputSystem;
    }
    bool HasOpenGLContext() const noexcept { return m_Window.HasOpenGLContext(); }

  protected:
    void Close() noexcept { m_ShouldStop = true; }

    Config m_Config;

  private:
    bool InitializeWindow();
    void DestroyWindow() noexcept;
    void ShutdownPlatform() noexcept;
    void FrameLoop();

    Window m_Window;
    std::unique_ptr<InputSystem> m_InputSystem;
    bool m_MemoryInitialized = false;
    bool m_ShouldStop = false;
    bool m_RanOnce = false;
    float m_LastDeltaTime = 0.0f;
    float m_InterpolationAlpha = 0.0f;
    double m_LastFrameTime = 0.0;
    FrameTiming m_Timing;
};

} // namespace Engine
