// Gamepad.hpp
//
// One stable per-joystick-ID slot (INPUT-002/P05). The public API uses engine
// button/axis enums; platform types stay in the implementation.
#pragma once

#include "InputCodes.hpp"

#include <array>
#include <string>

namespace Engine {

class Gamepad {
  public:
    explicit Gamepad(int jid);

    Gamepad(const Gamepad &) = delete;
    Gamepad &operator=(const Gamepad &) = delete;

    void Update() noexcept;

    int GetId() const noexcept { return m_Jid; }
    bool IsConnected() const noexcept { return m_Connected; }
    bool HadNameError() const noexcept { return m_NameError; }
    const std::string &GetName() const noexcept { return m_Name; }

    float GetAxis(GamepadAxis axis) const noexcept;
    bool IsButtonPressed(GamepadButton button) const noexcept;
    bool IsButtonJustPressed(GamepadButton button) const noexcept;
    bool IsButtonReleased(GamepadButton button) const noexcept;
    bool IsButtonJustReleased(GamepadButton button) const noexcept;

    // Compatibility overloads for one 0.x release. Prefer the enums above.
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
    bool m_HasData = false;
    std::string m_Name;
    std::array<float, static_cast<std::size_t>(GamepadAxis::Count)> m_Axes{};
    std::array<unsigned char, static_cast<std::size_t>(GamepadButton::Count)> m_Buttons{};
    std::array<unsigned char, static_cast<std::size_t>(GamepadButton::Count)> m_PreviousButtons{};
};

} // namespace Engine
