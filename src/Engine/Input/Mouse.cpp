#include "Engine/Input/Mouse.hpp"
#include <GLFW/glfw3.h>
#include <algorithm>

namespace Engine {

Mouse::Mouse()
    : m_Position(0.0f), m_PreviousPosition(0.0f), m_PositionDelta(0.0f), m_ScrollDelta(0.0f) {
    m_ButtonStates.fill(RELEASED);
    m_PreviousButtonStates.fill(RELEASED);
}

void Mouse::Update() {
    m_PreviousButtonStates = m_ButtonStates;
    m_PositionDelta = m_Position - m_PreviousPosition;
    m_PreviousPosition = m_Position;

    for (int i = 0; i < m_ButtonStates.size(); ++i) {
        if (m_PreviousButtonStates[i] == PRESSED && m_ButtonStates[i] == PRESSED) {
            m_ButtonStates[i] = PRESSED;
        } else if (m_PreviousButtonStates[i] == RELEASED && m_ButtonStates[i] == RELEASED) {
            m_ButtonStates[i] = RELEASED;
        } else if (m_PreviousButtonStates[i] == RELEASED && m_ButtonStates[i] == PRESSED) {
            m_ButtonStates[i] = JUST_PRESSED;
        } else if (m_PreviousButtonStates[i] == PRESSED && m_ButtonStates[i] == RELEASED) {
            m_ButtonStates[i] = JUST_RELEASED;
        }
    }

    m_ScrollDelta = glm::vec2(0.0f); // Reset scroll delta after use
}

void Mouse::SetButtonState(int button, int action) {
    if (button < 0 || button >= static_cast<int>(m_ButtonStates.size())) return;

    if (action == GLFW_PRESS) {
        m_ButtonStates[button] = PRESSED;
    } else if (action == GLFW_RELEASE) {
        m_ButtonStates[button] = RELEASED;
    }
}

void Mouse::SetCursorPosition(double xpos, double ypos) {
    m_Position = glm::vec2(static_cast<float>(xpos), static_cast<float>(ypos));
}

void Mouse::SetScrollOffset(double xoffset, double yoffset) {
    m_ScrollDelta = glm::vec2(static_cast<float>(xoffset), static_cast<float>(yoffset));
}

Mouse::ButtonState Mouse::GetButtonState(int button) const {
    if (button < 0 || button >= static_cast<int>(m_ButtonStates.size())) return RELEASED;
    return m_ButtonStates[button];
}

bool Mouse::IsButtonPressed(int button) const {
    return GetButtonState(button) == PRESSED;
}

bool Mouse::IsButtonJustPressed(int button) const {
    return GetButtonState(button) == JUST_PRESSED;
}

bool Mouse::IsButtonReleased(int button) const {
    return GetButtonState(button) == RELEASED;
}

bool Mouse::IsButtonJustReleased(int button) const {
    return GetButtonState(button) == JUST_RELEASED;
}

void Mouse::SetCursorMode(int mode) {
    GLFWwindow* window = glfwGetCurrentContext();
    if (window) {
        glfwSetInputMode(window, GLFW_CURSOR, mode);
    }
}

}
