// Application.cpp
// LIFE-001: exception-safe ownership with defined teardown order.
// TIME-001/P04: fixed/variable timing, idle waits, frame limiter.
// PLAT-001/P05: platform window/event abstraction and GL function table.
#include "Engine/Core/Application.hpp"

#include "Engine/Core/Profiler.hpp"

#include "Engine/Memory/Memory.hpp"

#include <chrono>
#include <climits>
#include <cmath>
#include <exception>
#include <stdexcept>
#include <thread>

namespace Engine {

namespace {
// Single active application per process (LIFE-001/QUAL-001).
Application *s_ActiveApplication = nullptr;
} // namespace

Application::Application(const Config &config) : m_Config(config), m_Window() {
    if (s_ActiveApplication != nullptr) {
        throw std::logic_error("An Application instance is already active in this process");
    }
    s_ActiveApplication = this;

    if (m_Config.width == 0 || m_Config.height == 0 ||
        m_Config.width > static_cast<std::size_t>(INT_MAX) ||
        m_Config.height > static_cast<std::size_t>(INT_MAX)) {
        s_ActiveApplication = nullptr;
        throw std::invalid_argument(
            "Config width/height must be nonzero and within signed int range");
    }

    // P04: reject timing configurations that would divide by zero or produce
    // an unbounded catch-up loop.
    // ENG-P1-008 (F12): also bound impractical finite values (a 1e-300 Hz step
    // never ticks; a 1e9 Hz step can never keep up).
    const auto rateOk = [](double rate) {
        return std::isfinite(rate) && rate >= kMinRate && rate <= kMaxRate;
    };
    const bool invalidTiming = !rateOk(m_Config.fixedUpdateRate) || m_Config.maxCatchUpSteps == 0 ||
                               m_Config.maxCatchUpSteps > kMaxCatchUpLimit ||
                               (m_Config.frameLimiter && !rateOk(m_Config.frameLimitRate));
    if (invalidTiming) {
        s_ActiveApplication = nullptr;
        throw std::invalid_argument("Config timing requires rates in [1, 10000] Hz and "
                                    "maxCatchUpSteps in [1, 1000]");
    }

    try {
        if (!Memory::Init(m_Config.memory)) {
            throw std::runtime_error("Memory::Init failed or already initialized");
        }
        m_MemoryInitialized = true;

        if (!InitializeWindow()) {
            throw std::runtime_error("Failed to initialize application window");
        }

        m_InputSystem = std::make_unique<InputSystem>(m_Window);
    } catch (...) {
        m_InputSystem.reset();
        DestroyWindow();
        ShutdownPlatform();
        s_ActiveApplication = nullptr;
        throw;
    }
}

Application::~Application() {
    m_InputSystem.reset();
    DestroyWindow();
    ShutdownPlatform();
    if (s_ActiveApplication == this) {
        s_ActiveApplication = nullptr;
    }
}

bool Application::InitializeWindow() {
    WindowConfig config;
    config.title = m_Config.title;
    config.width = m_Config.width;
    config.height = m_Config.height;
    config.vsync = m_Config.vsync;
    config.diagnostics = m_Config.diagnostics;
    config.fullscreen = m_Config.fullscreen;
    config.contextMajor = m_Config.contextMajor;
    config.contextMinor = m_Config.contextMinor;
    config.createOpenGLContext = m_Config.createOpenGLContext;
    return m_Window.Create(config);
}

void Application::DestroyWindow() noexcept {
    // LIFE-001 defined teardown order: input (which detaches its callbacks)
    // dies first while the window is still alive, then the window.
    m_InputSystem.reset();
    m_Window.Destroy();
}

void Application::ShutdownPlatform() noexcept {
    if (m_MemoryInitialized) {
        Memory::Shutdown();
        m_MemoryInitialized = false;
    }
}

void Application::FrameLoop() {
    // TIME-001/P04: baseline immediately before the loop; no init/test time in
    // the first delta. The accumulator persists across frames.
    constexpr double kIdleWaitSeconds = 0.1;
    const double fixedDelta = 1.0 / m_Config.fixedUpdateRate;
    double accumulator = 0.0;
    m_LastFrameTime = m_Window.GetTime();
    // ENG-P1-008: false right after an idle wait, so the edges the wait
    // delivered are not cleared before the next active frame consumes them.
    bool beginInputFrame = true;

    while (!m_ShouldStop && !m_Window.ShouldClose()) {
        const auto frameStart = std::chrono::steady_clock::now();

        // P03: the linear allocator is a frame scratch arena. Clear it at the
        // start of every frame so Initialize and previous-frame allocations
        // cannot leak into user Update/Render code.
        Memory::ResetFrameArena();
        Profiler::BeginFrame(); // P19: publish last frame's CPU scopes

        // TIME-001: double-precision timing, finite nonnegative capped delta.
        double now = m_Window.GetTime();
        double rawDelta = now - m_LastFrameTime;
        m_LastFrameTime = now;
        if (!(rawDelta > 0.0) || std::isnan(rawDelta)) {
            rawDelta = 0.0;
        }
        if (rawDelta > static_cast<double>(kMaxDeltaTime)) {
            rawDelta = static_cast<double>(kMaxDeltaTime);
        }
        const float deltaTime = static_cast<float>(rawDelta);
        m_LastDeltaTime = deltaTime;

        // INPUT-001 frame contract: BeginFrame -> PollEvents -> Update.
        {
            ENGINE_PROFILE_SCOPE("Poll input");
            if (beginInputFrame) {
                m_InputSystem->BeginFrame();
            }
            beginInputFrame = true;
            m_Window.PollEvents();
            m_InputSystem->Update();
        }

        // P05: deliver queued window events to the application hook. Focus loss
        // is handled synchronously by InputSystem's Window handler, so the
        // event is informational here.
        for (const WindowEvent &event : m_Window.TakeEvents()) {
            OnWindowEvent(event);
        }

        if (m_ShouldStop || m_Window.ShouldClose()) {
            break;
        }

        // TIME-001/P04: pause and minimized frames wait for events instead of
        // spinning. Discard the waited time so it cannot become simulation
        // time on the next active frame.
        const bool paused = m_Config.pauseWhenUnfocused && !m_Window.IsFocused();
        if (paused || m_Window.GetFramebufferWidth() == 0 || m_Window.GetFramebufferHeight() == 0) {
            // Callbacks fired by this wait land in the input system after its
            // Update; keep them for the next frame instead of clearing them.
            m_Window.WaitEventsTimeout(kIdleWaitSeconds);
            m_LastFrameTime = m_Window.GetTime();
            beginInputFrame = false;
            ++m_Timing.idleWaits;
            continue;
        }

        // P12: per-frame input processing before this frame's fixed ticks.
        {
            ENGINE_PROFILE_SCOPE("ProcessInput");
            ++m_Timing.activeFrames;
            ProcessInput(deltaTime);
        }
        if (m_ShouldStop) {
            break;
        }

        // P04: fixed-step accumulator. Drop time beyond the catch-up budget
        // rather than allowing a spiral, then run at most that many steps.
        accumulator += static_cast<double>(deltaTime);
        const double maxAccumulated = fixedDelta * static_cast<double>(m_Config.maxCatchUpSteps);
        if (accumulator > maxAccumulated) {
            const double dropped = accumulator - maxAccumulated;
            m_Timing.droppedSeconds += dropped;
            m_Timing.droppedSteps +=
                static_cast<std::uint64_t>(std::floor(dropped / fixedDelta + kTickTolerance));
            accumulator = maxAccumulated;
        }
        // ENG-P1-008 (F12): one floor per frame instead of repeated subtraction,
        // so 3 * (1/60) never rounds down to 2 steps.
        std::size_t due =
            static_cast<std::size_t>(std::floor(accumulator / fixedDelta + kTickTolerance));
        if (due > m_Config.maxCatchUpSteps) {
            due = m_Config.maxCatchUpSteps;
        }
        std::size_t ran = 0;
        while (ran < due && !m_ShouldStop) {
            {
                ENGINE_PROFILE_SCOPE("FixedUpdate");
                FixedUpdate(static_cast<float>(fixedDelta));
            }
            ++ran;
            ++m_Timing.fixedSteps;
        }
        accumulator -= static_cast<double>(ran) * fixedDelta;
        if (accumulator < 0.0) {
            accumulator = 0.0; // within the tolerated remainder of a boundary
        }
        if (m_ShouldStop) {
            break;
        }

        m_InterpolationAlpha = static_cast<float>(accumulator / fixedDelta);
        if (!(m_InterpolationAlpha >= 0.0f && m_InterpolationAlpha < 1.0f)) {
            m_InterpolationAlpha = 0.0f;
        }

        {
            ENGINE_PROFILE_SCOPE("Update");
            Update(deltaTime);
        }
        if (m_Window.HasOpenGLContext()) {
            ENGINE_PROFILE_SCOPE("Render");
            Render();
        }

        if (m_Window.HasOpenGLContext()) {
            ENGINE_PROFILE_SCOPE("Present");
            m_Window.SwapBuffers();
        }

        // P04: optional frame limiter for vsync-disabled presentation.
        if (m_Config.frameLimiter && !m_Config.vsync) {
            const auto frameEnd = std::chrono::steady_clock::now();
            const double targetSeconds = 1.0 / m_Config.frameLimitRate;
            const double elapsedSeconds =
                std::chrono::duration<double>(frameEnd - frameStart).count();
            if (elapsedSeconds < targetSeconds) {
                std::this_thread::sleep_for(
                    std::chrono::duration<double>(targetSeconds - elapsedSeconds));
            }
        }
    }
}

void Application::Run() {
    if (m_RanOnce) {
        throw std::logic_error("Application::Run may only be called once");
    }
    m_RanOnce = true;

    std::exception_ptr pendingException = nullptr;
    bool initializeCompleted = false;

    try {
        Initialize();
        initializeCompleted = true;
        FrameLoop();
    } catch (...) {
        pendingException = std::current_exception();
    }

    if (initializeCompleted) {
        try {
            Shutdown();
        } catch (...) {
            if (pendingException == nullptr) {
                pendingException = std::current_exception();
            }
        }
    }

    // ENG-P1-007 (F10): input borrows end here, but the window, its GL context
    // and the memory service stay alive until ~Application. Members of the
    // derived class are destroyed before the base destructor runs, so their
    // GPU objects and pool allocations are released while the context and
    // allocators still exist, whether Run returned or Initialize threw.
    m_InputSystem.reset();

    if (pendingException != nullptr) {
        std::rethrow_exception(pendingException);
    }
}

double Application::GetTime() const noexcept { return m_Window.GetTime(); }

} // namespace Engine
