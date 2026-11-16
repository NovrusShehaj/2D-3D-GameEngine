#define GL_GLEXT_PROTOTYPES
// Application.cpp
// LIFE-001: exception-safe ownership with defined teardown order.
// TIME-001: double-precision baseline, capped deltas, stop-after-close.
// PLAT-001: documented context baseline, framebuffer/viewport handling.
#include "Engine/Core/Application.hpp"

#include "Engine/Core/Log.hpp"
#include "Engine/Memory/Memory.hpp"

#include <GLFW/glfw3.h>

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

void ErrorCallback(int error, const char *description) noexcept {
    Log::Error("[glfw] error ", error, ": ", description != nullptr ? description : "unknown");
}

Application *AppFromWindow(GLFWwindow *window) noexcept {
    if (window == nullptr)
        return nullptr;
    return static_cast<Application *>(glfwGetWindowUserPointer(window));
}

} // namespace

void Application::HandleResize(GLFWwindow *window, int width, int height) noexcept {
    // PLAT-001: logical and framebuffer sizes are distinct (high-DPI);
    // zero-size frames skip render/swap rather than dividing by zero.
    if (auto *app = AppFromWindow(window)) {
        app->m_Width = static_cast<std::size_t>(width > 0 ? width : 0);
        app->m_Height = static_cast<std::size_t>(height > 0 ? height : 0);
    }
}

void Application::HandleFramebufferResize(GLFWwindow *window, int width, int height) noexcept {
    if (auto *app = AppFromWindow(window)) {
        app->m_FramebufferWidth = static_cast<std::size_t>(width > 0 ? width : 0);
        app->m_FramebufferHeight = static_cast<std::size_t>(height > 0 ? height : 0);
    }
}

void Application::HandleWindowClose(GLFWwindow *window) noexcept {
    if (auto *app = AppFromWindow(window)) {
        app->Close(); // TIME-001: close is honored before another update.
    }
}

Application::Application(const Config &config)
    : m_Config(config), m_Width(config.width), m_Height(config.height) {
    // LIFE-001: one owner per process; also guards against partial global
    // state from a second concurrent application.
    if (s_ActiveApplication != nullptr) {
        throw std::logic_error("An Application instance is already active in this process");
    }
    s_ActiveApplication = this;

    // PLAT-001: dimensions must be positive and fit GLFW's signed API range.
    if (m_Width == 0 || m_Height == 0 || m_Width > static_cast<std::size_t>(INT_MAX) ||
        m_Height > static_cast<std::size_t>(INT_MAX)) {
        s_ActiveApplication = nullptr;
        throw std::invalid_argument(
            "Config width/height must be nonzero and within signed int range");
    }

    // P04: reject timing configurations that would divide by zero or produce
    // an unbounded catch-up loop.
    const bool invalidTiming = !std::isfinite(m_Config.fixedUpdateRate) ||
                               !(m_Config.fixedUpdateRate > 0.0) || m_Config.maxCatchUpSteps == 0 ||
                               (m_Config.frameLimiter && (!std::isfinite(m_Config.frameLimitRate) ||
                                                          !(m_Config.frameLimitRate > 0.0)));
    if (invalidTiming) {
        s_ActiveApplication = nullptr;
        throw std::invalid_argument(
            "Config timing requires finite positive rates and maxCatchUpSteps >= 1");
    }

    try {
        // MEM-003/P03: Init is transactional; failure aborts construction.
        if (!Memory::Init(m_Config.memory)) {
            throw std::runtime_error("Memory::Init failed or already initialized");
        }
        m_MemoryInitialized = true;

        if (!InitializeWindow()) {
            throw std::runtime_error("Failed to initialize application window");
        }

        // LIFE-001: input is created while the window is alive and destroyed
        // before the window (DestroyWindow ordering below).
        m_InputSystem = std::make_unique<InputSystem>(m_Window);
    } catch (...) {
        // LIFE-001: roll back everything acquired so far, then rethrow.
        m_InputSystem.reset();
        DestroyWindow();
        ShutdownPlatform();
        s_ActiveApplication = nullptr;
        throw;
    }
}

Application::~Application() {
    // LIFE-001: destructor never calls user hooks; native resources are
    // released here only if Run() was never reached (Run releases its own).
    m_InputSystem.reset();
    DestroyWindow();
    ShutdownPlatform();
    if (s_ActiveApplication == this) {
        s_ActiveApplication = nullptr;
    }
}

bool Application::InitializeWindow() {
    if (m_Window != nullptr) {
        return true;
    }

    glfwSetErrorCallback(ErrorCallback);
    if (glfwInit() != GLFW_TRUE) {
        Log::Error("Failed to initialize GLFW");
        return false;
    }
    m_GlfwInitialized = true; // LIFE-001: exactly one matching glfwTerminate.

    glfwDefaultWindowHints();
    glfwWindowHint(GLFW_CONTEXT_VERSION_MAJOR, m_Config.contextMajor);
    glfwWindowHint(GLFW_CONTEXT_VERSION_MINOR, m_Config.contextMinor);
    glfwWindowHint(GLFW_OPENGL_PROFILE, GLFW_OPENGL_CORE_PROFILE);
    glfwWindowHint(GLFW_RESIZABLE, GLFW_TRUE);
    if (!m_Config.createOpenGLContext) {
        glfwWindowHint(GLFW_CLIENT_API, GLFW_NO_API); // Headless test window.
    }

    if (m_Config.fullscreen && glfwGetPrimaryMonitor() == nullptr)
        throw std::runtime_error("Fullscreen requested without a primary monitor");

    m_Window = glfwCreateWindow(static_cast<int>(m_Width), static_cast<int>(m_Height),
                                m_Config.title.c_str(),
                                m_Config.fullscreen ? glfwGetPrimaryMonitor() : nullptr, nullptr);
    if (m_Window == nullptr) {
        // PLAT-001: the GLFW error callback names the reason (unsupported
        // context, missing platform, invalid monitor, ...). glfwTerminate
        // is NOT called here; the constructor rollback terminates once.
        Log::Error("Failed to create GLFW window (requested GL ", m_Config.contextMajor, ".",
                   m_Config.contextMinor, " core)");
        return false;
    }

    if (m_Config.createOpenGLContext) {
        glfwMakeContextCurrent(m_Window);
        glfwSwapInterval(m_Config.vsync ? 1 : 0);
        m_HasGLContext = true;
    }

    if (m_Config.diagnostics) {
        Log::Info("GLFW ", glfwGetVersionString(), "; context ",
                  m_HasGLContext ? glfwGetWindowAttrib(m_Window, GLFW_CONTEXT_VERSION_MAJOR) : 0,
                  '.',
                  m_HasGLContext ? glfwGetWindowAttrib(m_Window, GLFW_CONTEXT_VERSION_MINOR) : 0,
                  "; vsync ", m_Config.vsync ? "on" : "off");
    }
    // PLAT-001: record both logical and framebuffer sizes.
    int fbWidth = 0;
    int fbHeight = 0;
    glfwGetFramebufferSize(m_Window, &fbWidth, &fbHeight);
    if (fbWidth > 0)
        m_FramebufferWidth = static_cast<std::size_t>(fbWidth);
    if (fbHeight > 0)
        m_FramebufferHeight = static_cast<std::size_t>(fbHeight);

    if (m_HasGLContext)
        glViewport(0, 0, fbWidth, fbHeight);
    glfwSetWindowUserPointer(m_Window, this);
    glfwSetWindowSizeCallback(m_Window, HandleResize);
    glfwSetFramebufferSizeCallback(m_Window, HandleFramebufferResize);
    glfwSetWindowCloseCallback(m_Window, HandleWindowClose);
    return true;
}

void Application::DestroyWindow() noexcept {
    // LIFE-001 defined teardown order: input (which detaches its callbacks)
    // dies first while the window is still alive, then the window.
    m_InputSystem.reset();
    if (m_Window != nullptr) {
        // Clear all callbacks before destruction so no event can re-enter.
        glfwSetWindowCloseCallback(m_Window, nullptr);
        glfwSetFramebufferSizeCallback(m_Window, nullptr);
        glfwSetWindowSizeCallback(m_Window, nullptr);
        glfwSetWindowUserPointer(m_Window, nullptr);
        glfwDestroyWindow(m_Window);
        m_Window = nullptr;
        m_HasGLContext = false;
    }
}

void Application::ShutdownPlatform() noexcept {
    // LIFE-001: GLFW dies after the window; Memory last. Each teardown step
    // runs at most once, tracked by explicit flags.
    if (m_GlfwInitialized) {
        glfwTerminate();
        m_GlfwInitialized = false;
    }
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
    m_LastFrameTime = glfwGetTime();

    while (!m_ShouldStop && glfwWindowShouldClose(m_Window) == 0) {
        const auto frameStart = std::chrono::steady_clock::now();

        // P03: the linear allocator is a frame scratch arena. Clear it at the
        // start of every frame so Initialize and previous-frame allocations
        // cannot leak into user Update/Render code.
        Memory::ResetFrameArena();

        // TIME-001: double-precision timing, finite nonnegative capped delta.
        double now = glfwGetTime();
        double rawDelta = now - m_LastFrameTime;
        m_LastFrameTime = now;
        if (!(rawDelta > 0.0) || std::isnan(rawDelta)) {
            rawDelta = 0.0; // Clock went backwards or produced zero/NaN.
        }
        if (rawDelta > static_cast<double>(kMaxDeltaTime)) {
            rawDelta = static_cast<double>(kMaxDeltaTime);
        }
        const float deltaTime = static_cast<float>(rawDelta);
        m_LastDeltaTime = deltaTime;

        // INPUT-001 frame contract: BeginFrame -> PollEvents -> Update.
        m_InputSystem->BeginFrame();
        glfwPollEvents();
        m_InputSystem->Update();

        // TIME-001: after polling a close event, stop before another
        // update/render pass (the old code updated once more).
        if (m_ShouldStop || glfwWindowShouldClose(m_Window) != 0) {
            break;
        }

        // TIME-001/P04: pause and minimized frames wait for events instead of
        // spinning. Discard the waited time so it cannot become simulation
        // time on the next active frame.
        if (m_Config.pauseWhenUnfocused &&
            glfwGetWindowAttrib(m_Window, GLFW_FOCUSED) != GLFW_TRUE) {
            glfwWaitEventsTimeout(kIdleWaitSeconds);
            m_LastFrameTime = glfwGetTime();
            continue;
        }

        // PLAT-001: a zero-size framebuffer (minimized) skips render/swap.
        int fbWidth = 0;
        int fbHeight = 0;
        glfwGetFramebufferSize(m_Window, &fbWidth, &fbHeight);
        if (fbWidth <= 0 || fbHeight <= 0) {
            glfwWaitEventsTimeout(kIdleWaitSeconds);
            m_LastFrameTime = glfwGetTime();
            continue;
        }

        m_FramebufferWidth = static_cast<std::size_t>(fbWidth);
        m_FramebufferHeight = static_cast<std::size_t>(fbHeight);

        // P04: fixed-step accumulator. Drop time beyond the catch-up budget
        // rather than allowing a spiral, then run at most that many steps.
        accumulator += static_cast<double>(deltaTime);
        const double maxAccumulated = fixedDelta * static_cast<double>(m_Config.maxCatchUpSteps);
        if (accumulator > maxAccumulated) {
            accumulator = maxAccumulated;
        }
        while (accumulator >= fixedDelta) {
            FixedUpdate(static_cast<float>(fixedDelta));
            accumulator -= fixedDelta;
            if (m_ShouldStop) {
                break;
            }
        }
        if (m_ShouldStop) {
            break;
        }

        m_InterpolationAlpha = static_cast<float>(accumulator / fixedDelta);
        if (!(m_InterpolationAlpha >= 0.0f && m_InterpolationAlpha < 1.0f)) {
            m_InterpolationAlpha = 0.0f;
        }

        Update(deltaTime);
        if (m_HasGLContext) {
            glViewport(0, 0, fbWidth, fbHeight);
            Render();
        }

        if (m_HasGLContext) {
            glfwSwapBuffers(m_Window);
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
    // LIFE-001: Run executes exactly once; repeated calls are rejected.
    if (m_RanOnce) {
        throw std::logic_error("Application::Run may only be called once");
    }
    m_RanOnce = true;

    std::exception_ptr pendingException = nullptr;
    bool initializeCompleted = false;

    try {
        Initialize();
        initializeCompleted = true; // Set only if Initialize returned normally.
        FrameLoop();
    } catch (...) {
        // LIFE-001: the first exception is rethrown after native teardown.
        pendingException = std::current_exception();
    }

    // Pairing rule: user Shutdown runs exactly when Initialize completed
    // (normally). If Initialize itself threw, Shutdown is not called.
    if (initializeCompleted) {
        try {
            Shutdown();
        } catch (...) {
            if (pendingException == nullptr) {
                pendingException = std::current_exception();
            }
        }
    }

    // LIFE-001: unconditional native teardown in defined order.
    m_InputSystem.reset();
    DestroyWindow();
    ShutdownPlatform();

    if (pendingException != nullptr) {
        std::rethrow_exception(pendingException);
    }
}

double Application::GetTime() const noexcept { return m_GlfwInitialized ? glfwGetTime() : 0.0; }

} // namespace Engine
