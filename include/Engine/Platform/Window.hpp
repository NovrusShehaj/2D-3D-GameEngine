// Window.hpp
//
// P05: engine-owned window and GL-context abstraction. Platform and graphics
// headers are implementation details of the platform source, not this header.
#pragma once

#include <cstddef>
#include <functional>
#include <memory>
#include <string>
#include <vector>

#include "Engine/Input/InputCodes.hpp"

namespace Engine {

struct WindowConfig {
    std::string title = "Game Engine";
    std::size_t width = 1280;
    std::size_t height = 720;
    bool vsync = true;
    bool diagnostics = false;
    bool fullscreen = false;
    int contextMajor = 3;
    int contextMinor = 3;
    bool createOpenGLContext = true;
};

enum class WindowEventType {
    Resize,
    FramebufferResize,
    FocusGained,
    FocusLost,
    CloseRequested,
    ContentScale
};

struct WindowEvent {
    WindowEventType type = WindowEventType::Resize;
    int width = 0;
    int height = 0;
    float xscale = 1.0f;
    float yscale = 1.0f;
};

class Window {
  public:
    Window() noexcept;
    ~Window();

    Window(const Window &) = delete;
    Window &operator=(const Window &) = delete;

    bool Create(const WindowConfig &config);
    void Destroy() noexcept;
    bool IsValid() const noexcept;

    void PollEvents() noexcept;
    void WaitEventsTimeout(double timeout) noexcept;
    void SwapBuffers() noexcept;

    bool ShouldClose() const noexcept;
    void RequestClose() noexcept;
    double GetTime() const noexcept;

    bool HasOpenGLContext() const noexcept { return m_HasGLContext; }
    std::size_t GetWidth() const noexcept;
    std::size_t GetHeight() const noexcept;
    std::size_t GetFramebufferWidth() const noexcept;
    std::size_t GetFramebufferHeight() const noexcept;
    float GetContentScaleX() const noexcept;
    float GetContentScaleY() const noexcept;
    bool IsFocused() const noexcept;

    void SetCursorMode(CursorMode mode) noexcept;
    CursorMode GetCursorMode() const noexcept;

    // Internal integration: InputSystem uses this to reset state synchronously
    // when focus is lost. The handler must not throw.
    void SetFocusLostHandler(std::function<void()> handler) noexcept;

    // Events accumulated since the previous call. Main-thread only.
    std::vector<WindowEvent> TakeEvents();

    // Native platform handle for the input implementation. Not a public API type.
    void *GetNativeHandle() const noexcept;

  private:
    struct Impl;
    std::unique_ptr<Impl> m_Impl;
    bool m_HasGLContext = false;
};

} // namespace Engine
