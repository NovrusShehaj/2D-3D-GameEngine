// Window.cpp
// P05: GLFW and the GL loader are confined to the platform implementation.
#include "Engine/Platform/Window.hpp"

#include "../Render/GlUtil.hpp"
#include "Engine/Core/Log.hpp"

#include <glad/gl.h>

#define GLFW_INCLUDE_NONE
#include <GLFW/glfw3.h>

#include <climits>
#include <cstring>
#include <string_view>
#include <utility>

namespace Engine {
namespace {

void GlfwErrorCallback(int error, const char *description) noexcept {
    Log::Error("[glfw] error ", error, ": ", description != nullptr ? description : "unknown");
}

void GLAPIENTRY GlDebugCallback(GLenum, GLenum type, GLuint id, GLenum severity, GLsizei length,
                                const GLchar *message, const void *) noexcept {
    if (message == nullptr) {
        return;
    }
    const auto text = std::string_view(message, static_cast<std::size_t>(length));
    if (severity == GL_DEBUG_SEVERITY_HIGH) {
        Log::Error("[gl] id ", id, " type ", type, ": ", text);
    } else if (severity == GL_DEBUG_SEVERITY_MEDIUM) {
        Log::Warning("[gl] id ", id, " type ", type, ": ", text);
    } else {
        Log::Debug("[gl] id ", id, " type ", type, ": ", text);
    }
}

// ENG-P1-007 (F10): one window (and so one GLFW instance and one GL context)
// per process. A second live Window used to call glfwTerminate under the first.
const Window *s_LeaseHolder = nullptr;

} // namespace

struct Window::Impl {
    GLFWwindow *handle = nullptr;
    bool glfwInitialized = false;
    bool shouldClose = false;
    bool focused = true;
    int width = 0;
    int height = 0;
    int fbWidth = 0;
    int fbHeight = 0;
    float xscale = 1.0f;
    float yscale = 1.0f;
    CursorMode cursorMode = CursorMode::Normal;
    std::vector<WindowEvent> events;
    std::function<void()> focusLostHandler;

    static Impl *From(GLFWwindow *window) noexcept {
        return static_cast<Impl *>(glfwGetWindowUserPointer(window));
    }

    static void PushEvent(Impl *self, WindowEvent event) noexcept {
        try {
            self->events.push_back(event);
        } catch (...) {
            Log::Error("Window event queue allocation failed; event dropped");
        }
    }

    static void HandleSize(GLFWwindow *window, int width, int height) noexcept {
        auto *self = From(window);
        if (self == nullptr) {
            return;
        }
        self->width = width > 0 ? width : 0;
        self->height = height > 0 ? height : 0;
        PushEvent(self,
                  {WindowEventType::Resize, self->width, self->height, self->xscale, self->yscale});
    }

    static void HandleFramebufferSize(GLFWwindow *window, int width, int height) noexcept {
        auto *self = From(window);
        if (self == nullptr) {
            return;
        }
        self->fbWidth = width > 0 ? width : 0;
        self->fbHeight = height > 0 ? height : 0;
        PushEvent(self, {WindowEventType::FramebufferResize, self->fbWidth, self->fbHeight,
                         self->xscale, self->yscale});
    }

    static void HandleFocus(GLFWwindow *window, int focused) noexcept {
        auto *self = From(window);
        if (self == nullptr) {
            return;
        }
        self->focused = focused == GLFW_TRUE;
        PushEvent(self, {self->focused ? WindowEventType::FocusGained : WindowEventType::FocusLost,
                         self->width, self->height, self->xscale, self->yscale});
        if (!self->focused && self->focusLostHandler) {
            try {
                self->focusLostHandler();
            } catch (...) {
                Log::Error("Window focus-lost handler threw; ignored");
            }
        }
    }

    static void HandleClose(GLFWwindow *window) noexcept {
        auto *self = From(window);
        if (self == nullptr) {
            return;
        }
        self->shouldClose = true;
        PushEvent(self, {WindowEventType::CloseRequested, self->width, self->height, self->xscale,
                         self->yscale});
    }

    static void HandleContentScale(GLFWwindow *window, float xscale, float yscale) noexcept {
        auto *self = From(window);
        if (self == nullptr) {
            return;
        }
        self->xscale = xscale;
        self->yscale = yscale;
        PushEvent(self,
                  {WindowEventType::ContentScale, self->fbWidth, self->fbHeight, xscale, yscale});
    }
};

Window::Window() noexcept = default;

Window::~Window() { Destroy(); }

bool Window::Create(const WindowConfig &config) {
    Destroy();
    if (config.width == 0 || config.height == 0 ||
        config.width > static_cast<std::size_t>(INT_MAX) ||
        config.height > static_cast<std::size_t>(INT_MAX)) {
        Log::Error("Window width/height must be nonzero and within signed int range");
        return false;
    }

    if (s_LeaseHolder != nullptr) {
        Log::Error("Another Window is already live; the engine supports one window and GL "
                   "context per process");
        return false;
    }

    m_Impl = std::make_unique<Impl>();
    s_LeaseHolder = this;
    glfwSetErrorCallback(GlfwErrorCallback);
    if (glfwInit() != GLFW_TRUE) {
        Log::Error("Failed to initialize GLFW");
        m_Impl.reset();
        s_LeaseHolder = nullptr;
        return false;
    }
    m_Impl->glfwInitialized = true;

    glfwDefaultWindowHints();
    glfwWindowHint(GLFW_CONTEXT_VERSION_MAJOR, config.contextMajor);
    glfwWindowHint(GLFW_CONTEXT_VERSION_MINOR, config.contextMinor);
    glfwWindowHint(GLFW_OPENGL_PROFILE, GLFW_OPENGL_CORE_PROFILE);
    glfwWindowHint(GLFW_OPENGL_FORWARD_COMPAT, GLFW_TRUE);
    glfwWindowHint(GLFW_RESIZABLE, GLFW_TRUE);
    if (config.diagnostics) {
        glfwWindowHint(GLFW_OPENGL_DEBUG_CONTEXT, GLFW_TRUE);
    }
    if (!config.createOpenGLContext) {
        glfwWindowHint(GLFW_CLIENT_API, GLFW_NO_API);
    }

    GLFWmonitor *monitor = nullptr;
    if (config.fullscreen) {
        monitor = glfwGetPrimaryMonitor();
        if (monitor == nullptr) {
            Log::Error("Fullscreen requested without a primary monitor");
            Destroy();
            return false;
        }
    }

    m_Impl->handle =
        glfwCreateWindow(static_cast<int>(config.width), static_cast<int>(config.height),
                         config.title.c_str(), monitor, nullptr);
    if (m_Impl->handle == nullptr) {
        Log::Error("Failed to create GLFW window (requested GL ", config.contextMajor, ".",
                   config.contextMinor, " core)");
        Destroy();
        return false;
    }

    glfwSetWindowUserPointer(m_Impl->handle, m_Impl.get());
    glfwSetWindowSizeCallback(m_Impl->handle, &Impl::HandleSize);
    glfwSetFramebufferSizeCallback(m_Impl->handle, &Impl::HandleFramebufferSize);
    glfwSetWindowFocusCallback(m_Impl->handle, &Impl::HandleFocus);
    glfwSetWindowCloseCallback(m_Impl->handle, &Impl::HandleClose);
    glfwSetWindowContentScaleCallback(m_Impl->handle, &Impl::HandleContentScale);

    glfwGetWindowSize(m_Impl->handle, &m_Impl->width, &m_Impl->height);
    glfwGetFramebufferSize(m_Impl->handle, &m_Impl->fbWidth, &m_Impl->fbHeight);
    glfwGetWindowContentScale(m_Impl->handle, &m_Impl->xscale, &m_Impl->yscale);
    m_Impl->focused = glfwGetWindowAttrib(m_Impl->handle, GLFW_FOCUSED) == GLFW_TRUE;

    if (config.createOpenGLContext) {
        glfwMakeContextCurrent(m_Impl->handle);
        glfwSwapInterval(config.vsync ? 1 : 0);
        if (gladLoadGL(reinterpret_cast<GLADloadfunc>(glfwGetProcAddress)) == 0) {
            Log::Error("Failed to load the OpenGL 3.3 core function table");
            Destroy();
            return false;
        }
        m_HasGLContext = true;
        Render::Detail::SetContextLive(true);

        if (GLAD_GL_KHR_debug != 0 && glad_glDebugMessageCallback != nullptr) {
            glEnable(GL_DEBUG_OUTPUT);
            glEnable(GL_DEBUG_OUTPUT_SYNCHRONOUS);
            glDebugMessageCallback(GlDebugCallback, nullptr);
        }
    }

    if (config.diagnostics) {
        Log::Info("GLFW ", glfwGetVersionString(), "; context ",
                  config.createOpenGLContext
                      ? glfwGetWindowAttrib(m_Impl->handle, GLFW_CONTEXT_VERSION_MAJOR)
                      : 0,
                  '.',
                  config.createOpenGLContext
                      ? glfwGetWindowAttrib(m_Impl->handle, GLFW_CONTEXT_VERSION_MINOR)
                      : 0,
                  "; vsync ", config.vsync ? "on" : "off");
    }
    return true;
}

void Window::Destroy() noexcept {
    if (!m_Impl) {
        return;
    }
    if (m_HasGLContext) {
        // GL objects still alive after this point are orphaned, never deleted.
        Render::Detail::SetContextLive(false);
    }
    if (m_Impl->handle != nullptr) {
        glfwSetWindowSizeCallback(m_Impl->handle, nullptr);
        glfwSetFramebufferSizeCallback(m_Impl->handle, nullptr);
        glfwSetWindowFocusCallback(m_Impl->handle, nullptr);
        glfwSetWindowCloseCallback(m_Impl->handle, nullptr);
        glfwSetWindowContentScaleCallback(m_Impl->handle, nullptr);
        glfwSetWindowUserPointer(m_Impl->handle, nullptr);
        glfwDestroyWindow(m_Impl->handle);
        m_Impl->handle = nullptr;
    }
    if (m_Impl->glfwInitialized) {
        glfwTerminate();
        m_Impl->glfwInitialized = false;
    }
    // Keep the last logical/framebuffer dimensions and content scale available
    // to callers after teardown (the old Application getters did the same).
    m_HasGLContext = false;
    if (s_LeaseHolder == this) {
        s_LeaseHolder = nullptr;
    }
}

bool Window::IsValid() const noexcept { return m_Impl != nullptr && m_Impl->handle != nullptr; }

void Window::PollEvents() noexcept {
    if (m_Impl != nullptr && m_Impl->handle != nullptr) {
        glfwPollEvents();
    }
}

void Window::WaitEventsTimeout(double timeout) noexcept {
    if (m_Impl != nullptr && m_Impl->handle != nullptr) {
        glfwWaitEventsTimeout(timeout);
    }
}

void Window::SwapBuffers() noexcept {
    if (m_Impl != nullptr && m_Impl->handle != nullptr) {
        glfwSwapBuffers(m_Impl->handle);
    }
}

bool Window::ShouldClose() const noexcept {
    if (m_Impl == nullptr || m_Impl->handle == nullptr) {
        return true;
    }
    return m_Impl->shouldClose || glfwWindowShouldClose(m_Impl->handle) != 0;
}

void Window::RequestClose() noexcept {
    if (m_Impl != nullptr && m_Impl->handle != nullptr) {
        m_Impl->shouldClose = true;
        glfwSetWindowShouldClose(m_Impl->handle, GLFW_TRUE);
    }
}

double Window::GetTime() const noexcept {
    return (m_Impl != nullptr && m_Impl->glfwInitialized) ? glfwGetTime() : 0.0;
}

std::size_t Window::GetWidth() const noexcept {
    if (m_Impl == nullptr) {
        return 0;
    }
    int width = m_Impl->width;
    int height = m_Impl->height;
    if (m_Impl->handle != nullptr) {
        glfwGetWindowSize(m_Impl->handle, &width, &height);
    }
    return width > 0 ? static_cast<std::size_t>(width) : 0;
}

std::size_t Window::GetHeight() const noexcept {
    if (m_Impl == nullptr) {
        return 0;
    }
    int width = m_Impl->width;
    int height = m_Impl->height;
    if (m_Impl->handle != nullptr) {
        glfwGetWindowSize(m_Impl->handle, &width, &height);
    }
    return height > 0 ? static_cast<std::size_t>(height) : 0;
}

std::size_t Window::GetFramebufferWidth() const noexcept {
    if (m_Impl == nullptr) {
        return 0;
    }
    int width = m_Impl->fbWidth;
    int height = m_Impl->fbHeight;
    if (m_Impl->handle != nullptr) {
        glfwGetFramebufferSize(m_Impl->handle, &width, &height);
    }
    return width > 0 ? static_cast<std::size_t>(width) : 0;
}

std::size_t Window::GetFramebufferHeight() const noexcept {
    if (m_Impl == nullptr) {
        return 0;
    }
    int width = m_Impl->fbWidth;
    int height = m_Impl->fbHeight;
    if (m_Impl->handle != nullptr) {
        glfwGetFramebufferSize(m_Impl->handle, &width, &height);
    }
    return height > 0 ? static_cast<std::size_t>(height) : 0;
}

float Window::GetContentScaleX() const noexcept {
    return m_Impl != nullptr ? m_Impl->xscale : 1.0f;
}

float Window::GetContentScaleY() const noexcept {
    return m_Impl != nullptr ? m_Impl->yscale : 1.0f;
}

bool Window::IsFocused() const noexcept {
    if (m_Impl == nullptr || m_Impl->handle == nullptr) {
        return false;
    }
    return glfwGetWindowAttrib(m_Impl->handle, GLFW_FOCUSED) == GLFW_TRUE;
}

void Window::SetCursorMode(CursorMode mode) noexcept {
    if (m_Impl == nullptr || m_Impl->handle == nullptr) {
        return;
    }
    int glfwMode = GLFW_CURSOR_NORMAL;
    switch (mode) {
    case CursorMode::Normal:
        glfwMode = GLFW_CURSOR_NORMAL;
        break;
    case CursorMode::Hidden:
        glfwMode = GLFW_CURSOR_HIDDEN;
        break;
    case CursorMode::Disabled:
        glfwMode = GLFW_CURSOR_DISABLED;
        break;
    }
    m_Impl->cursorMode = mode;
    glfwSetInputMode(m_Impl->handle, GLFW_CURSOR, glfwMode);
}

CursorMode Window::GetCursorMode() const noexcept {
    return m_Impl != nullptr ? m_Impl->cursorMode : CursorMode::Normal;
}

void Window::SetFocusLostHandler(std::function<void()> handler) noexcept {
    if (m_Impl == nullptr) {
        return;
    }
    try {
        m_Impl->focusLostHandler = std::move(handler);
    } catch (...) {
        Log::Error("Window focus-lost handler assignment failed; ignored");
    }
}

std::vector<WindowEvent> Window::TakeEvents() {
    if (m_Impl == nullptr) {
        return {};
    }
    std::vector<WindowEvent> events = std::move(m_Impl->events);
    m_Impl->events.clear();
    return events;
}

void *Window::GetNativeHandle() const noexcept {
    return m_Impl != nullptr ? static_cast<void *>(m_Impl->handle) : nullptr;
}

} // namespace Engine
