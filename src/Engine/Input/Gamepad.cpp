#include "Engine/Input/Gamepad.hpp"
#include <cstring>

namespace Engine {

Gamepad::Gamepad(int jid)
    : m_Jid(jid), m_Connected(false), m_Axes{}, m_Buttons{}, m_PreviousButtons{} {
    Update(); // Initial check and data fetch
}

void Gamepad::Update() {
    // Store current button states as previous
    m_PreviousButtons = m_Buttons;

    if (glfwJoystickIsGamepad(m_Jid)) {
        m_Connected = true;

        GLFWgamepadstate state;
        if (glfwGetGamepadState(m_Jid, &state)) {
            std::memcpy(m_Axes.data(), state.axes, sizeof(float) * (GLFW_GAMEPAD_AXIS_LAST + 1));
            std::memcpy(m_Buttons.data(), state.buttons, sizeof(unsigned char) * (GLFW_GAMEPAD_BUTTON_LAST + 1));

            const char* name = glfwGetGamepadName(m_Jid);
            m_Name = name ? name : "Unknown Gamepad";
        }
    } else {
        m_Connected = false;
        m_Name = "";
        m_Axes.fill(0.0f);
        m_Buttons.fill(0);
    }
}

float Gamepad::GetAxis(int axis) const {
    if (axis >= 0 && axis <= GLFW_GAMEPAD_AXIS_LAST)
        return m_Axes[axis];
    return 0.0f;
}

bool Gamepad::IsButtonPressed(int button) const {
    if (button >= 0 && button <= GLFW_GAMEPAD_BUTTON_LAST)
        return m_Buttons[button] == GLFW_PRESS;
    return false;
}

bool Gamepad::IsButtonJustPressed(int button) const {
    if (button >= 0 && button <= GLFW_GAMEPAD_BUTTON_LAST)
        return m_Buttons[button] == GLFW_PRESS && m_PreviousButtons[button] == GLFW_RELEASE;
    return false;
}

bool Gamepad::IsButtonReleased(int button) const {
    if (button >= 0 && button <= GLFW_GAMEPAD_BUTTON_LAST)
        return m_Buttons[button] == GLFW_RELEASE;
    return false;
}

bool Gamepad::IsButtonJustReleased(int button) const {
    if (button >= 0 && button <= GLFW_GAMEPAD_BUTTON_LAST)
        return m_Buttons[button] == GLFW_RELEASE && m_PreviousButtons[button] == GLFW_PRESS;
    return false;
}

} // namespace Engine
