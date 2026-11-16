// Gamepad.cpp
// INPUT-002: stable identity, disconnect/failed-fetch state reset.
// P05: GLFW gamepad state is mapped into engine arrays.
#include "Engine/Input/Gamepad.hpp"

#define GLFW_INCLUDE_NONE
#include <GLFW/glfw3.h>

#include <cstring>

namespace Engine {

Gamepad::Gamepad(int jid) : m_Jid(jid) { Update(); }

void Gamepad::Update() noexcept {
    m_PreviousButtons = m_Buttons;

    if (m_Jid < 0 || m_Jid > GLFW_JOYSTICK_LAST || !glfwJoystickPresent(m_Jid) ||
        !glfwJoystickIsGamepad(m_Jid)) {
        if (m_Connected || m_HasData) {
            ResetState();
        }
        m_Connected = false;
        m_Name.clear();
        return;
    }

    GLFWgamepadstate state;
    if (glfwGetGamepadState(m_Jid, &state) != 0) {
        const bool newlyConnected = !m_Connected;
        m_Connected = true;
        m_HasData = true;
        std::memcpy(m_Axes.data(), state.axes, sizeof(m_Axes));
        std::memcpy(m_Buttons.data(), state.buttons, sizeof(m_Buttons));
        if (newlyConnected) {
            try {
                const char *name = glfwGetGamepadName(m_Jid);
                m_Name = name != nullptr ? name : "Unknown Gamepad";
            } catch (...) {
                m_Name.clear();
                m_NameError = true;
            }
        }
    } else {
        ResetState();
        m_Connected = false;
        m_Name.clear();
    }
}

void Gamepad::ResetState() noexcept {
    m_Axes.fill(0.0f);
    m_Buttons.fill(0);
    m_PreviousButtons.fill(0);
    m_HasData = false;
}

float Gamepad::GetAxis(GamepadAxis axis) const noexcept {
    if (IsValid(axis) && m_Connected) {
        return m_Axes[static_cast<std::size_t>(axis)];
    }
    return 0.0f;
}

float Gamepad::GetAxis(int axis) const noexcept {
    if (axis >= 0 && axis < static_cast<int>(GamepadAxis::Count)) {
        return GetAxis(static_cast<GamepadAxis>(axis));
    }
    return 0.0f;
}

bool Gamepad::IsButtonPressed(GamepadButton button) const noexcept {
    if (IsValid(button) && m_Connected) {
        return m_Buttons[static_cast<std::size_t>(button)] == GLFW_PRESS;
    }
    return false;
}

bool Gamepad::IsButtonPressed(int button) const noexcept {
    if (button >= 0 && button < static_cast<int>(GamepadButton::Count)) {
        return IsButtonPressed(static_cast<GamepadButton>(button));
    }
    return false;
}

bool Gamepad::IsButtonJustPressed(GamepadButton button) const noexcept {
    if (IsValid(button) && m_Connected) {
        const std::size_t index = static_cast<std::size_t>(button);
        return m_Buttons[index] == GLFW_PRESS && m_PreviousButtons[index] == GLFW_RELEASE;
    }
    return false;
}

bool Gamepad::IsButtonJustPressed(int button) const noexcept {
    if (button >= 0 && button < static_cast<int>(GamepadButton::Count)) {
        return IsButtonJustPressed(static_cast<GamepadButton>(button));
    }
    return false;
}

bool Gamepad::IsButtonReleased(GamepadButton button) const noexcept {
    return !IsButtonPressed(button);
}

bool Gamepad::IsButtonReleased(int button) const noexcept { return !IsButtonPressed(button); }

bool Gamepad::IsButtonJustReleased(GamepadButton button) const noexcept {
    if (IsValid(button) && m_Connected) {
        const std::size_t index = static_cast<std::size_t>(button);
        return m_Buttons[index] == GLFW_RELEASE && m_PreviousButtons[index] == GLFW_PRESS;
    }
    return false;
}

bool Gamepad::IsButtonJustReleased(int button) const noexcept {
    if (button >= 0 && button < static_cast<int>(GamepadButton::Count)) {
        return IsButtonJustReleased(static_cast<GamepadButton>(button));
    }
    return false;
}

} // namespace Engine
