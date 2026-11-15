// InputSystem.hpp
//
// Owns the input devices and GLFW event ingress (LIFE-001/INPUT-001/002).
//
// Contract:
//  * Borrowed handle: the InputSystem borrows its GLFWwindow and does not
//    affect the window's lifetime. It must be destroyed before the window.
//  * Callback ownership: while alive, InputSystem owns the key, mouse
//    button, cursor, scroll, and joystick callbacks of its window/instance.
//    The destructor detaches them before any device state dies, so no
//    callback can fire into a destroyed system (LIFE-001).
//  * Frame phases: call BeginFrame() before glfwPollEvents() and Update()
//    after it, before user Update. BeginFrame expires last frame's edges;
//    Update finalizes deltas/scroll and polls gamepads.
//  * Gamepads: stable per-ID slots for the InputSystem lifetime (INPUT-002).
//    GetGamepad(id) is an explicit lookup (nullptr when absent; never
//    throws); GetFirstGamepad() returns the lowest connected ID or nullptr.
//    Hotplug updates membership and the connected count.
#pragma once

#include "Gamepad.hpp"
#include "Keyboard.hpp"
#include "Mouse.hpp"

#include <GLFW/glfw3.h> // GLFW_JOYSTICK_LAST; GLFW is a public dependency.
#include <array>
#include <cstddef>
#include <memory>

struct GLFWwindow;

namespace Engine {

class InputSystem {
  public:
    static constexpr std::size_t kMaxJoysticks = static_cast<std::size_t>(GLFW_JOYSTICK_LAST) + 1;

    explicit InputSystem(GLFWwindow *window);
    ~InputSystem();

    InputSystem(const InputSystem &) = delete;
    InputSystem &operator=(const InputSystem &) = delete;

    void BeginFrame() noexcept; // Expire per-frame edges; before PollEvents.
    void Update() noexcept;     // Finalize deltas, poll gamepads; after PollEvents.

    Keyboard &GetKeyboard() noexcept { return m_Keyboard; }
    Mouse &GetMouse() noexcept { return m_Mouse; }

    // Explicit per-ID lookup; nullptr when the ID is invalid or absent.
    // Borrowed for the InputSystem lifetime (INPUT-002).
    Gamepad *GetGamepad(int id) noexcept;
    // Lowest-ID connected gamepad or nullptr (no throw; Sandbox-safe).
    Gamepad *GetFirstGamepad() noexcept;

    int GetConnectedGamepadCount() const noexcept { return m_ConnectedGamepads; }

    // Internal: owner of the process-global GLFW joystick callback. GLFW
    // registers joystick callbacks per-library, so exactly one InputSystem
    // may exist per process (enforced in the constructor).
    static InputSystem *s_ActiveInputSystem;
    void OnJoystickEvent(int jid, int event) noexcept;
    bool CallbackFailed() const noexcept { return m_CallbackFailed; }
    void RecordCallbackFailure() noexcept { m_CallbackFailed = true; }
    GLFWwindow *GetWindow() const noexcept { return m_Window; }
    const Keyboard &GetKeyboard() const noexcept { return m_Keyboard; }
    const Mouse &GetMouse() const noexcept { return m_Mouse; }

  private:
    void AttachCallbacks();
    void DetachCallbacks() noexcept;
    void RefreshGamepads() noexcept;

    GLFWwindow *m_Window; // Borrowed.
    Keyboard m_Keyboard;
    Mouse m_Mouse;
    std::array<std::unique_ptr<Gamepad>, kMaxJoysticks> m_Gamepads; // Stable slots.
    int m_ConnectedGamepads = 0;
    bool m_CallbackFailed = false;
    bool m_CallbacksAttached = false;
};

} // namespace Engine
