// InputSystem.hpp
//
// Owns input device state and platform event ingress (INPUT-001/002/P05).
//
// Contract:
//  * Borrowed handle: the InputSystem borrows its Window and must be destroyed
//    before the Window.
//  * Callback ownership: while alive, InputSystem owns the key, mouse button,
//    cursor, scroll, character, and joystick callbacks of its window/instance.
//    The destructor detaches them before device state dies.
//  * Frame phases: BeginFrame before platform polling, Update after it. The
//    Window drives focus events; InputSystem resets state synchronously.
//  * Gamepads: stable per-ID slots for the InputSystem lifetime.
#pragma once

#include "Gamepad.hpp"
#include "Keyboard.hpp"
#include "Mouse.hpp"

#include <array>
#include <cstddef>
#include <memory>

namespace Engine {

class Window;

class InputSystem {
  public:
    // The platform supports 16 joystick IDs; the engine mirrors that limit
    // without exposing the platform constant.
    static constexpr std::size_t kMaxJoysticks = 16;

    explicit InputSystem(Window &window);
    ~InputSystem();

    InputSystem(const InputSystem &) = delete;
    InputSystem &operator=(const InputSystem &) = delete;

    void BeginFrame() noexcept;
    void Update() noexcept;

    Keyboard &GetKeyboard() noexcept { return m_Keyboard; }
    Mouse &GetMouse() noexcept { return m_Mouse; }

    Gamepad *GetGamepad(int id) noexcept;
    Gamepad *GetFirstGamepad() noexcept;
    int GetConnectedGamepadCount() const noexcept { return m_ConnectedGamepads; }

    Window &GetWindow() noexcept;
    const Window &GetWindow() const noexcept;

    // The platform registers joystick callbacks per-library, so exactly one
    // InputSystem may exist per process (enforced in the constructor).
    void OnJoystickEvent(int jid, int event) noexcept;
    void OnFocusLost() noexcept;

    bool CallbackFailed() const noexcept { return m_CallbackFailed; }
    void RecordCallbackFailure() noexcept { m_CallbackFailed = true; }
    const Keyboard &GetKeyboard() const noexcept { return m_Keyboard; }
    const Mouse &GetMouse() const noexcept { return m_Mouse; }

  private:
    void *NativeWindow() const noexcept;
    void AttachCallbacks();
    void DetachCallbacks() noexcept;
    void RefreshGamepads() noexcept;

    Window *m_Window;
    Keyboard m_Keyboard;
    Mouse m_Mouse;
    std::array<std::unique_ptr<Gamepad>, kMaxJoysticks> m_Gamepads;
    int m_ConnectedGamepads = 0;
    bool m_CallbackFailed = false;
    bool m_CallbacksAttached = false;
};

} // namespace Engine
