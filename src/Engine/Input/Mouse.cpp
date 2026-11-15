// Mouse.cpp
// INPUT-001: edge flags separate from held state, accumulated scroll,
// initial cursor sampling, and owner-window cursor mode.
#include "Engine/Input/Mouse.hpp"

#include <GLFW/glfw3.h>

namespace Engine {

Mouse::Mouse(GLFWwindow *owningWindow) noexcept : m_OwningWindow(owningWindow) {
    m_Raw.fill(false);
    m_JustPressed.fill(false);
    m_JustReleased.fill(false);
    // INPUT-001: sample the initial cursor so the first delta is not a jump
    // from (0,0) to the real position.
    if (m_OwningWindow != nullptr) {
        double x = 0.0;
        double y = 0.0;
        glfwGetCursorPos(m_OwningWindow, &x, &y);
        m_Position = glm::dvec2(x, y);
    }
    m_PreviousPosition = m_Position;
}

void Mouse::BeginFrame() noexcept {
    // Per-frame edges expire exactly once per frame (INPUT-001).
    m_JustPressed.fill(false);
    m_JustReleased.fill(false);
    m_PreviousPosition = m_Position;
}

void Mouse::EndFrame() noexcept {
    m_PositionDelta = glm::vec2(m_Position - m_PreviousPosition);
    m_ScrollDelta = glm::vec2(m_ScrollAccum);
    m_ScrollAccum = glm::dvec2(0.0, 0.0); // Reset exactly once per frame.
}

void Mouse::SetButtonState(int button, int action) noexcept {
    if (button < 0 || button >= static_cast<int>(kButtonCount)) {
        return;
    }
    const std::size_t index = static_cast<std::size_t>(button);
    if (action == GLFW_PRESS) {
        if (!m_Raw[index]) {
            m_JustPressed[index] = true;
        }
        m_Raw[index] = true;
    } else if (action == GLFW_RELEASE) {
        if (m_Raw[index]) {
            m_JustReleased[index] = true;
        }
        m_Raw[index] = false;
    }
}

void Mouse::SetCursorPosition(double xpos, double ypos) noexcept {
    m_Position = glm::dvec2(xpos, ypos);
}

void Mouse::SetScrollOffset(double xoffset, double yoffset) noexcept {
    // INPUT-001: accumulate; the old code overwrote prior events.
    m_ScrollAccum += glm::dvec2(xoffset, yoffset);
}

void Mouse::OnFocusLost() noexcept {
    m_Raw.fill(false);
    m_JustPressed.fill(false);
    m_JustReleased.fill(false);
    m_ScrollAccum = glm::dvec2(0.0, 0.0);
    m_ScrollDelta = glm::vec2(0.0f);
    m_PositionDelta = glm::vec2(0.0f);
    m_PreviousPosition = m_Position;
}

Mouse::ButtonState Mouse::GetButtonState(int button) const noexcept {
    if (button < 0 || button >= static_cast<int>(kButtonCount)) {
        return RELEASED;
    }
    const std::size_t i = static_cast<std::size_t>(button);
    if (m_JustPressed[i] && !m_JustReleased[i]) {
        return JUST_PRESSED;
    }
    if (m_JustReleased[i] && !m_JustPressed[i]) {
        return JUST_RELEASED;
    }
    if (m_JustPressed[i] && m_JustReleased[i]) {
        return JUST_PRESSED; // Same-frame tap surfaces as the press edge.
    }
    return m_Raw[i] ? PRESSED : RELEASED;
}

bool Mouse::IsButtonPressed(int button) const noexcept {
    if (button < 0 || button >= static_cast<int>(kButtonCount))
        return false;
    return m_Raw[static_cast<std::size_t>(button)];
}

bool Mouse::IsButtonJustPressed(int button) const noexcept {
    if (button < 0 || button >= static_cast<int>(kButtonCount))
        return false;
    return m_JustPressed[static_cast<std::size_t>(button)];
}

bool Mouse::IsButtonReleased(int button) const noexcept { return !IsButtonPressed(button); }

bool Mouse::IsButtonJustReleased(int button) const noexcept {
    if (button < 0 || button >= static_cast<int>(kButtonCount))
        return false;
    return m_JustReleased[static_cast<std::size_t>(button)];
}

glm::vec2 Mouse::GetPosition() const noexcept { return glm::vec2(m_Position); }

glm::vec2 Mouse::GetPositionDelta() const noexcept { return m_PositionDelta; }

glm::vec2 Mouse::GetScrollDelta() const noexcept { return m_ScrollDelta; }

void Mouse::SetCursorMode(int mode) noexcept {
    // INPUT-001: apply to the owning window; the old code used
    // glfwGetCurrentContext(), which is not necessarily this window.
    if (m_OwningWindow != nullptr) {
        glfwSetInputMode(m_OwningWindow, GLFW_CURSOR, mode);
    }
}

} // namespace Engine
