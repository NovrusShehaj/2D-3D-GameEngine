// Gamepad.cpp
// INPUT-002: stable identity, disconnect/failed-fetch state reset.
#include "Engine/Input/Gamepad.hpp"

#include <cstring>

namespace Engine {

Gamepad::Gamepad(int jid) : m_Jid(jid) {
    Update(); // Initial poll; absent devices simply stay disconnected.
}

void Gamepad::Update() noexcept {
    m_PreviousButtons = m_Buttons;

    if (m_Jid < 0 || m_Jid > GLFW_JOYSTICK_LAST || !glfwJoystickPresent(m_Jid) ||
        !glfwJoystickIsGamepad(m_Jid)) {
        if (m_Connected || m_HasData) {
            ResetState(); // INPUT-002: no stale buttons survive a disconnect.
        }
        m_Connected = false;
        m_Name.clear();
        return;
    }

    GLFWgamepadstate state;
    if (glfwGetGamepadState(m_Jid, &state)) {
        const bool newlyConnected = !m_Connected;
        m_Connected = true;
        m_HasData = true;
        std::memcpy(m_Axes.data(), state.axes, sizeof(float) * (GLFW_GAMEPAD_AXIS_LAST + 1));
        std::memcpy(m_Buttons.data(), state.buttons,
                    sizeof(unsigned char) * (GLFW_GAMEPAD_BUTTON_LAST + 1));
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
        // INPUT-002: failed fetch must not expose stale input.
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

float Gamepad::GetAxis(int axis) const noexcept {
    if (axis >= 0 && axis <= GLFW_GAMEPAD_AXIS_LAST && m_Connected) {
        return m_Axes[static_cast<std::size_t>(axis)];
    }
    return 0.0f;
}

bool Gamepad::IsButtonPressed(int button) const noexcept {
    if (button >= 0 && button <= GLFW_GAMEPAD_BUTTON_LAST && m_Connected) {
        return m_Buttons[static_cast<std::size_t>(button)] == GLFW_PRESS;
    }
    return false;
}

bool Gamepad::IsButtonJustPressed(int button) const noexcept {
    if (button >= 0 && button <= GLFW_GAMEPAD_BUTTON_LAST && m_Connected) {
        const std::size_t i = static_cast<std::size_t>(button);
        return m_Buttons[i] == GLFW_PRESS && m_PreviousButtons[i] == GLFW_RELEASE;
    }
    return false;
}

bool Gamepad::IsButtonReleased(int button) const noexcept { return !IsButtonPressed(button); }

bool Gamepad::IsButtonJustReleased(int button) const noexcept {
    if (button >= 0 && button <= GLFW_GAMEPAD_BUTTON_LAST && m_Connected) {
        const std::size_t i = static_cast<std::size_t>(button);
        return m_Buttons[i] == GLFW_RELEASE && m_PreviousButtons[i] == GLFW_PRESS;
    }
    return false;
}

} // namespace Engine
