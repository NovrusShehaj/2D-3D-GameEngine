// Application.hpp
//
// Engine foundation application (LIFE-001/TIME-001/PLAT-001).
//
// Ownership and lifetime contract (LIFE-001):
//  * An Application exclusively owns its GLFWwindow, its InputSystem, and
//    the Memory service for its lifetime. Exactly one Application may be
//    alive per process (GLFW global state; enforced).
//  * Construction is exception-safe: a failure at any acquisition point
//    releases everything acquired before it and rethrows.
//  * Run() executes Initialize -> loop(Update/Render) -> Shutdown. Native
//    resources (input, window, GLFW, Memory) are released by Run()'s exit
//    path or, if Run() was never called, by the destructor. The destructor
//    never calls user hooks (no derived virtual cleanup from base death).
//  * User hook exceptions: Run() guarantees Shutdown() runs after Initialize
//    succeeded, that native teardown always completes, and that the first
//    exception is rethrown to the caller after cleanup.
//
// Timing contract (TIME-001):
//  * The delta-time baseline is sampled immediately before the loop starts,
//    so the first frame does not include initialization/test time.
//  * Deltas are finite and nonnegative and capped at kMaxDeltaTime (0.25 s);
//    longer stalls (e.g. breakpoints) are clipped, dropping elapsed
//    simulation time. No fixed-step determinism is provided.
//
// Context and framebuffer contract (PLAT-001):
//  * The requested OpenGL context version is configurable (default 3.3
//    core; physical support requires validation on the running system).
//    Requesting a context the
//    system cannot supply makes construction fail with diagnostics.
//  * createOpenGLContext=false builds a contextless window for headless
//    tests; Render/Swap are skipped and GL calls are undefined in that mode.
//  * GetWidth/GetHeight are the logical window size;
//    GetFramebufferWidth/Height are the pixel size (high-DPI aware). The
//    GL viewport is initialized/updated only when a context exists. Frames
//    with a 0x0 framebuffer (minimized) skip Render and Swap.
#pragma once

#include <cstddef>
#include <memory>
#include <string>
#include <stdexcept>

#include "Engine/Input/InputSystem.hpp" // Public input access; GLFW is a public dependency.

struct GLFWwindow;

namespace Engine {

    struct Config {
        std::string title = "Game Engine";
        std::size_t width = 1280;
        std::size_t height = 720;
        bool vsync = true;
        bool diagnostics = false; // Optional startup version/context report; errors always report.
        bool fullscreen = false;
        int contextMajor = 3;           // PLAT-001: requested GL context baseline.
        int contextMinor = 3;
        bool createOpenGLContext = true; // false: contextless headless window.
        bool pauseWhenUnfocused = false; // TIME-001: optional pause policy.
    };

    class Application {
    public:
        static constexpr float kMaxDeltaTime = 0.25f; // TIME-001 stall cap.

        explicit Application(const Config& config);
        virtual ~Application();

        Application(const Application&) = delete;
        Application& operator=(const Application&) = delete;

        // Runs Initialize -> frame loop -> Shutdown exactly once per app.
        // Rethrows the first hook/construction-scope exception after native
        // cleanup. A second call throws std::logic_error.
        void Run();

        // Hooks for derived applications.
        virtual void Initialize() {}
        virtual void Update(float) {}
        virtual void Render() {}
        virtual void Shutdown() {}

        GLFWwindow* GetWindow() const noexcept { return m_Window; }
        double GetTime() const noexcept; // Seconds since GLFW init (double).
        float GetDeltaTime() const noexcept { return m_LastDeltaTime; }

        std::size_t GetWidth() const noexcept { return m_Width; }
        std::size_t GetHeight() const noexcept { return m_Height; }
        std::size_t GetFramebufferWidth() const noexcept { return m_FramebufferWidth; }
        std::size_t GetFramebufferHeight() const noexcept { return m_FramebufferHeight; }

        InputSystem& GetInputSystem() { if (!m_InputSystem) throw std::logic_error("Input unavailable after Run"); return *m_InputSystem; }
        const InputSystem& GetInputSystem() const { if (!m_InputSystem) throw std::logic_error("Input unavailable after Run"); return *m_InputSystem; }
        bool HasOpenGLContext() const noexcept { return m_HasGLContext; }

    protected:
        void Close() noexcept { m_ShouldStop = true; }

        Config m_Config;

    private:
        static void HandleResize(GLFWwindow*, int, int) noexcept;
        static void HandleFramebufferResize(GLFWwindow*, int, int) noexcept;
        static void HandleWindowClose(GLFWwindow*) noexcept;
        bool InitializeWindow();
        void DestroyWindow() noexcept;   // Window + input teardown ordering.
        void ShutdownPlatform() noexcept; // GLFW + Memory teardown (idempotent).
        void FrameLoop();

        GLFWwindow* m_Window = nullptr;
        std::unique_ptr<InputSystem> m_InputSystem;
        std::size_t m_Width = 0;
        std::size_t m_Height = 0;
        std::size_t m_FramebufferWidth = 0;
        std::size_t m_FramebufferHeight = 0;
        bool m_HasGLContext = false;
        bool m_MemoryInitialized = false;
        bool m_GlfwInitialized = false; // Exact glfwInit/glfwTerminate pairing.
        bool m_ShouldStop = false;
        bool m_RanOnce = false;
        float m_LastDeltaTime = 0.0f;
        double m_LastFrameTime = 0.0;
    };

} // namespace Engine
