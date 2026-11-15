// Gamepad.hpp
//
// One stable per-joystick-ID slot (INPUT-002).
//
// Contract:
//  * Each Gamepad tracks a fixed GLFW joystick ID for its whole lifetime.
//    Borrowed references stay valid until the owning InputSystem is
//    destroyed; detection never invalidates them (the old code rebuilt
//    owning pointers and invalidated references on every redetect).
//  * When the device is absent, or a state fetch fails, all button/axis
//    state is reset to the RELEASED/zero defaults; no stale inputs survive
//    a disconnect (the old code could retain stale state).
//  * GetAxis/IsButton* return defaults for invalid indices and never throw.
#pragma once

#include <GLFW/glfw3.h>
#include <array>
#include <string>

namespace Engine {

class Gamepad {
  public:
    explicit Gamepad(int jid);

    Gamepad(const Gamepad &) = delete;
    Gamepad &operator=(const Gamepad &) = delete;

    // Polls the device; safe for absent/unsupported joysticks.
    void Update() noexcept;

    int GetId() const noexcept { return m_Jid; }
    bool IsConnected() const noexcept { return m_Connected; }
    bool HadNameError() const noexcept { return m_NameError; }
    const std::string &GetName() const noexcept { return m_Name; }

    float GetAxis(int axis) const noexcept;
    bool IsButtonPressed(int button) const noexcept;
    bool IsButtonJustPressed(int button) const noexcept;
    bool IsButtonReleased(int button) const noexcept;
    bool IsButtonJustReleased(int button) const noexcept;

  private:
    void ResetState() noexcept;

    int m_Jid;
    bool m_Connected = false;
    bool m_NameError = false;
    bool m_HasData = false; // Fetched successfully at least once since connect.
    std::string m_Name;
    std::array<float, GLFW_GAMEPAD_AXIS_LAST + 1> m_Axes{};
    std::array<unsigned char, GLFW_GAMEPAD_BUTTON_LAST + 1> m_Buttons{};
    std::array<unsigned char, GLFW_GAMEPAD_BUTTON_LAST + 1> m_PreviousButtons{};
};

} // namespace Engine
