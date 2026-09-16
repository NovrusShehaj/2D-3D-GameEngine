// InputSystem.cpp
// LIFE-001: callbacks detach deterministically before devices die.
// INPUT-002: stable per-ID slots with hotplug membership updates.
// INPUT-003/QUAL-001: every GLFW callback boundary contains exceptions.
#include "Engine/Input/InputSystem.hpp"
#include "Engine/Core/Application.hpp"

#include <GLFW/glfw3.h>

#include <exception>
#include <iostream>
#include <stdexcept>

namespace Engine {
namespace {
    // INPUT-003: no exception may cross a GLFW C callback boundary; errors
    // are recorded as recoverable log lines instead.
    template <typename Fn>
    void ContainCallback(Fn&& fn) noexcept {
        try {
            fn();
        } catch (...) {
            if (InputSystem::s_ActiveInputSystem)
                InputSystem::s_ActiveInputSystem->RecordCallbackFailure();
        }
    }

    InputSystem* InputFromWindow(GLFWwindow* window) noexcept {
        auto* input = InputSystem::s_ActiveInputSystem;
        return input && input->GetWindow() == window ? input : nullptr;
    }

    void HandleKey(GLFWwindow* window, int key, int scancode, int action, int mods) noexcept {
        (void)scancode; (void)mods;
        ContainCallback([&] {
            if (auto* app = InputFromWindow(window)) {
                app->GetKeyboard().SetKeyState(key, action);
            }
        });
    }

    void HandleMouseButton(GLFWwindow* window, int button, int action, int mods) noexcept {
        (void)mods;
        ContainCallback([&] {
            if (auto* app = InputFromWindow(window)) {
                app->GetMouse().SetButtonState(button, action);
            }
        });
    }

    void HandleCursorPos(GLFWwindow* window, double xpos, double ypos) noexcept {
        ContainCallback([&] {
            if (auto* app = InputFromWindow(window)) {
                app->GetMouse().SetCursorPosition(xpos, ypos);
            }
        });
    }

    void HandleScroll(GLFWwindow* window, double xoffset, double yoffset) noexcept {
        ContainCallback([&] {
            if (auto* app = InputFromWindow(window)) {
                app->GetMouse().SetScrollOffset(xoffset, yoffset);
            }
        });
    }

    void HandleChar(GLFWwindow* window, unsigned int codepoint) noexcept {
        ContainCallback([&] {
            if (auto* app = InputFromWindow(window)) {
                app->GetKeyboard().AppendTextInput(codepoint);
            }
        });
    }

    void HandleWindowFocus(GLFWwindow* window, int focused) noexcept {
        ContainCallback([&] {
            if (focused != GLFW_TRUE) {
                if (auto* app = InputFromWindow(window)) {
                    // INPUT-001: focus loss releases keys/buttons and clears
                    // transients deterministically.
                    app->GetKeyboard().OnFocusLost();
                    app->GetMouse().OnFocusLost();
                }
            }
        });
    }

    void HandleJoystick(int jid, int event) noexcept {
        ContainCallback([&] {
            if (auto* app = InputSystem::s_ActiveInputSystem) {
                app->OnJoystickEvent(jid, event);
            }
        });
    }
} // namespace

// Global single-owner hook for the joystick callback, which GLFW registers
// per-library rather than per-window. Enforced single-application scope.
InputSystem* InputSystem::s_ActiveInputSystem = nullptr;

InputSystem::InputSystem(GLFWwindow* window)
    : m_Window(window), m_Mouse(window) {
    if (m_Window == nullptr) {
        throw std::runtime_error("InputSystem created with null window pointer");
    }
    if (s_ActiveInputSystem != nullptr) {
        throw std::runtime_error(
            "Only one InputSystem may exist per process (GLFW joystick "
            "callback is global; multi-window is unsupported)");
    }

    for (std::size_t jid = 0; jid < kMaxJoysticks; ++jid)
        m_Gamepads[jid] = std::make_unique<Gamepad>(static_cast<int>(jid));
    RefreshGamepads();
    AttachCallbacks();
    s_ActiveInputSystem = this;
}

InputSystem::~InputSystem() {
    // LIFE-001: detach first so no callback can re-enter dead devices.
    DetachCallbacks();
    s_ActiveInputSystem = nullptr;
}

void InputSystem::AttachCallbacks() {
    glfwSetKeyCallback(m_Window, HandleKey);
    glfwSetMouseButtonCallback(m_Window, HandleMouseButton);
    glfwSetCursorPosCallback(m_Window, HandleCursorPos);
    glfwSetScrollCallback(m_Window, HandleScroll);
    glfwSetCharCallback(m_Window, HandleChar);
    glfwSetWindowFocusCallback(m_Window, HandleWindowFocus);
    glfwSetJoystickCallback(HandleJoystick);
    m_CallbacksAttached = true;
}

void InputSystem::DetachCallbacks() noexcept {
    if (m_CallbacksAttached && m_Window != nullptr) {
        glfwSetKeyCallback(m_Window, nullptr);
        glfwSetMouseButtonCallback(m_Window, nullptr);
        glfwSetCursorPosCallback(m_Window, nullptr);
        glfwSetScrollCallback(m_Window, nullptr);
        glfwSetCharCallback(m_Window, nullptr);
        glfwSetWindowFocusCallback(m_Window, nullptr);
    }
    // The joystick callback is global: always clear it unconditionally.
    glfwSetJoystickCallback(nullptr);
    m_CallbacksAttached = false;
}

void InputSystem::BeginFrame() noexcept {
    // Expire last frame's edges before events are polled (INPUT-001).
    m_Keyboard.BeginFrame();
    m_Mouse.BeginFrame();
}

void InputSystem::Update() noexcept {
    // Finalize per-frame state exactly once (INPUT-001).
    m_Keyboard.Update();
    m_Mouse.EndFrame();
    m_ConnectedGamepads = 0;
    for (auto& pad : m_Gamepads) {
        if (pad) {
            pad->Update();
            if (pad->IsConnected()) ++m_ConnectedGamepads;
            if (pad->HadNameError()) m_CallbackFailed = true;
        }
    }
}

void InputSystem::RefreshGamepads() noexcept {
    m_ConnectedGamepads = 0;
    for (std::size_t jid = 0; jid < kMaxJoysticks; ++jid) {
        const bool present = glfwJoystickPresent(static_cast<int>(jid)) &&
                             glfwJoystickIsGamepad(static_cast<int>(jid));
        if (present) {
            m_Gamepads[jid]->Update();
            if (m_Gamepads[jid]->IsConnected()) ++m_ConnectedGamepads;
        } else if (m_Gamepads[jid]) {
            // Keep the slot object (reference stability) but reset its state.
            m_Gamepads[jid]->Update(); // Marks disconnected and clears state.
        }
    }
}

void InputSystem::OnJoystickEvent(int jid, int event) noexcept {
    if (jid < 0 || jid >= static_cast<int>(kMaxJoysticks)) {
        return;
    }
    if (event == GLFW_CONNECTED || event == GLFW_DISCONNECTED) {
        RefreshGamepads(); // Updates membership and the connected count.
    }
}

Gamepad* InputSystem::GetGamepad(int id) noexcept {
    if (id < 0 || id >= static_cast<int>(kMaxJoysticks)) {
        return nullptr;
    }
    Gamepad* pad = m_Gamepads[static_cast<std::size_t>(id)].get();
    return (pad != nullptr && pad->IsConnected()) ? pad : nullptr;
}

Gamepad* InputSystem::GetFirstGamepad() noexcept {
    for (std::size_t jid = 0; jid < kMaxJoysticks; ++jid) {
        Gamepad* pad = m_Gamepads[jid].get();
        if (pad != nullptr && pad->IsConnected()) {
            return pad; // Lowest connected ID (INPUT-002).
        }
    }
    return nullptr;
}

} // namespace Engine
