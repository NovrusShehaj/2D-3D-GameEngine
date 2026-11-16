// InputSystem.cpp
// LIFE-001: callbacks detach deterministically before devices die.
// INPUT-002: stable per-ID slots with hotplug membership updates.
// INPUT-003/QUAL-001: every GLFW callback boundary contains exceptions.
// P05: the public header has no GLFW types; the platform handle stays here.
#include "Engine/Input/InputSystem.hpp"

#include "Engine/Platform/Window.hpp"

#define GLFW_INCLUDE_NONE
#include <GLFW/glfw3.h>

#include <exception>
#include <stdexcept>

namespace Engine {

namespace {
// Process-global owner of the GLFW joystick callback. Kept out of the public
// header so applications cannot mutate it.
InputSystem *s_ActiveInputSystem = nullptr;

template <typename Fn> void ContainCallback(Fn &&fn) noexcept {
    try {
        fn();
    } catch (...) {
        if (s_ActiveInputSystem) {
            s_ActiveInputSystem->RecordCallbackFailure();
        }
    }
}

InputSystem *InputFromWindow(GLFWwindow *window) noexcept {
    auto *input = s_ActiveInputSystem;
    return input != nullptr && input->GetWindow().GetNativeHandle() == window ? input : nullptr;
}

void HandleKey(GLFWwindow *window, int key, int scancode, int action, int mods) noexcept {
    (void)scancode;
    (void)mods;
    ContainCallback([&] {
        if (auto *app = InputFromWindow(window)) {
            app->GetKeyboard().SetKeyState(key, action);
        }
    });
}

void HandleMouseButton(GLFWwindow *window, int button, int action, int mods) noexcept {
    (void)mods;
    ContainCallback([&] {
        if (auto *app = InputFromWindow(window)) {
            app->GetMouse().SetButtonState(button, action);
        }
    });
}

void HandleCursorPos(GLFWwindow *window, double xpos, double ypos) noexcept {
    ContainCallback([&] {
        if (auto *app = InputFromWindow(window)) {
            app->GetMouse().SetCursorPosition(xpos, ypos);
        }
    });
}

void HandleScroll(GLFWwindow *window, double xoffset, double yoffset) noexcept {
    ContainCallback([&] {
        if (auto *app = InputFromWindow(window)) {
            app->GetMouse().SetScrollOffset(xoffset, yoffset);
        }
    });
}

void HandleChar(GLFWwindow *window, unsigned int codepoint) noexcept {
    ContainCallback([&] {
        if (auto *app = InputFromWindow(window)) {
            app->GetKeyboard().AppendTextInput(codepoint);
        }
    });
}

void HandleJoystick(int jid, int event) noexcept {
    ContainCallback([&] {
        if (auto *app = s_ActiveInputSystem) {
            app->OnJoystickEvent(jid, event);
        }
    });
}
} // namespace

InputSystem::InputSystem(Window &window) : m_Window(&window), m_Mouse(&window) {
    if (m_Window == nullptr || m_Window->GetNativeHandle() == nullptr) {
        throw std::runtime_error("InputSystem created with an invalid window");
    }
    if (s_ActiveInputSystem != nullptr) {
        throw std::runtime_error("Only one InputSystem may exist per process (GLFW joystick "
                                 "callback is global; multi-window is unsupported)");
    }

    for (std::size_t jid = 0; jid < kMaxJoysticks; ++jid) {
        m_Gamepads[jid] = std::make_unique<Gamepad>(static_cast<int>(jid));
    }
    RefreshGamepads();
    AttachCallbacks();
    s_ActiveInputSystem = this;
    m_Window->SetFocusLostHandler([this] { OnFocusLost(); });
}

InputSystem::~InputSystem() {
    DetachCallbacks();
    if (m_Window != nullptr) {
        m_Window->SetFocusLostHandler({});
    }
    s_ActiveInputSystem = nullptr;
}

void *InputSystem::NativeWindow() const noexcept {
    return m_Window != nullptr ? m_Window->GetNativeHandle() : nullptr;
}

Window &InputSystem::GetWindow() noexcept { return *m_Window; }

const Window &InputSystem::GetWindow() const noexcept { return *m_Window; }

void InputSystem::AttachCallbacks() {
    auto *window = static_cast<GLFWwindow *>(NativeWindow());
    glfwSetKeyCallback(window, HandleKey);
    glfwSetMouseButtonCallback(window, HandleMouseButton);
    glfwSetCursorPosCallback(window, HandleCursorPos);
    glfwSetScrollCallback(window, HandleScroll);
    glfwSetCharCallback(window, HandleChar);
    glfwSetJoystickCallback(HandleJoystick);
    m_CallbacksAttached = true;
}

void InputSystem::DetachCallbacks() noexcept {
    auto *window = static_cast<GLFWwindow *>(NativeWindow());
    if (m_CallbacksAttached && window != nullptr) {
        glfwSetKeyCallback(window, nullptr);
        glfwSetMouseButtonCallback(window, nullptr);
        glfwSetCursorPosCallback(window, nullptr);
        glfwSetScrollCallback(window, nullptr);
        glfwSetCharCallback(window, nullptr);
    }
    glfwSetJoystickCallback(nullptr);
    m_CallbacksAttached = false;
}

void InputSystem::BeginFrame() noexcept {
    m_Keyboard.BeginFrame();
    m_Mouse.BeginFrame();
}

void InputSystem::Update() noexcept {
    m_Keyboard.Update();
    m_Mouse.EndFrame();
    m_ConnectedGamepads = 0;
    for (auto &pad : m_Gamepads) {
        if (pad) {
            pad->Update();
            if (pad->IsConnected()) {
                ++m_ConnectedGamepads;
            }
            if (pad->HadNameError()) {
                m_CallbackFailed = true;
            }
        }
    }
}

void InputSystem::OnFocusLost() noexcept {
    m_Keyboard.OnFocusLost();
    m_Mouse.OnFocusLost();
}

Gamepad *InputSystem::GetGamepad(int id) noexcept {
    if (id < 0 || static_cast<std::size_t>(id) >= kMaxJoysticks) {
        return nullptr;
    }
    auto &slot = m_Gamepads[static_cast<std::size_t>(id)];
    return slot && slot->IsConnected() ? slot.get() : nullptr;
}

Gamepad *InputSystem::GetFirstGamepad() noexcept {
    for (auto &slot : m_Gamepads) {
        if (slot && slot->IsConnected()) {
            return slot.get();
        }
    }
    return nullptr;
}

void InputSystem::OnJoystickEvent(int jid, int event) noexcept {
    if (jid < 0 || static_cast<std::size_t>(jid) >= kMaxJoysticks) {
        return;
    }
    if (event == GLFW_CONNECTED || event == GLFW_DISCONNECTED) {
        RefreshGamepads();
    }
}

void InputSystem::RefreshGamepads() noexcept {
    m_ConnectedGamepads = 0;
    for (std::size_t jid = 0; jid < kMaxJoysticks; ++jid) {
        const bool present = glfwJoystickPresent(static_cast<int>(jid)) == GLFW_TRUE &&
                             glfwJoystickIsGamepad(static_cast<int>(jid)) == GLFW_TRUE;
        if (present) {
            m_Gamepads[jid]->Update();
            if (m_Gamepads[jid]->IsConnected()) {
                ++m_ConnectedGamepads;
            }
        } else if (m_Gamepads[jid]) {
            m_Gamepads[jid]->Update();
        }
    }
}

} // namespace Engine
