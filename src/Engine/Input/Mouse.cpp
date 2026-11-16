// Mouse.cpp
// INPUT-001: edge flags separate from held state, accumulated scroll,
// initial cursor sampling, and owner-window cursor mode. P05 keeps GLFW in
// this implementation file.
#include "Engine/Input/Mouse.hpp"

#include "Engine/Platform/Window.hpp"

#define GLFW_INCLUDE_NONE
#include <GLFW/glfw3.h>

namespace Engine {

Mouse::Mouse(Window *owningWindow) noexcept : m_Window(owningWindow) {
    m_Raw.fill(false);
    m_JustPressed.fill(false);
    m_JustReleased.fill(false);
    if (m_Window != nullptr && m_Window->GetNativeHandle() != nullptr) {
        double x = 0.0;
        double y = 0.0;
        glfwGetCursorPos(static_cast<GLFWwindow *>(m_Window->GetNativeHandle()), &x, &y);
        m_PositionX = x;
        m_PositionY = y;
    }
    m_PreviousX = m_PositionX;
    m_PreviousY = m_PositionY;
}

void Mouse::BeginFrame() noexcept {
    m_JustPressed.fill(false);
    m_JustReleased.fill(false);
    m_PreviousX = m_PositionX;
    m_PreviousY = m_PositionY;
}

void Mouse::EndFrame() noexcept {
    m_PositionDelta.x = static_cast<float>(m_PositionX - m_PreviousX);
    m_PositionDelta.y = static_cast<float>(m_PositionY - m_PreviousY);
    m_ScrollDelta.x = static_cast<float>(m_ScrollAccumX);
    m_ScrollDelta.y = static_cast<float>(m_ScrollAccumY);
    m_ScrollAccumX = 0.0;
    m_ScrollAccumY = 0.0;
}

void Mouse::SetButtonState(MouseButton button, KeyAction action) noexcept {
    SetButtonState(static_cast<int>(button), static_cast<int>(action));
}

void Mouse::SetButtonState(int button, int action) noexcept {
    if (button < 0 || button >= static_cast<int>(kButtonCount)) {
        return;
    }
    const std::size_t index = static_cast<std::size_t>(button);
    if (action == static_cast<int>(KeyAction::Press)) {
        if (!m_Raw[index]) {
            m_JustPressed[index] = true;
        }
        m_Raw[index] = true;
    } else if (action == static_cast<int>(KeyAction::Release)) {
        if (m_Raw[index]) {
            m_JustReleased[index] = true;
        }
        m_Raw[index] = false;
    }
}

void Mouse::SetCursorPosition(double xpos, double ypos) noexcept {
    m_PositionX = xpos;
    m_PositionY = ypos;
}

void Mouse::SetScrollOffset(double xoffset, double yoffset) noexcept {
    m_ScrollAccumX += xoffset;
    m_ScrollAccumY += yoffset;
}

void Mouse::OnFocusLost() noexcept {
    m_Raw.fill(false);
    m_JustPressed.fill(false);
    m_JustReleased.fill(false);
    m_ScrollAccumX = 0.0;
    m_ScrollAccumY = 0.0;
    m_ScrollDelta = {};
    m_PositionDelta = {};
    m_PreviousX = m_PositionX;
    m_PreviousY = m_PositionY;
}

Mouse::ButtonState Mouse::GetButtonState(MouseButton button) const noexcept {
    return GetButtonState(static_cast<int>(button));
}

bool Mouse::IsButtonPressed(MouseButton button) const noexcept {
    return IsButtonPressed(static_cast<int>(button));
}

bool Mouse::IsButtonJustPressed(MouseButton button) const noexcept {
    return IsButtonJustPressed(static_cast<int>(button));
}

bool Mouse::IsButtonReleased(MouseButton button) const noexcept {
    return IsButtonReleased(static_cast<int>(button));
}

bool Mouse::IsButtonJustReleased(MouseButton button) const noexcept {
    return IsButtonJustReleased(static_cast<int>(button));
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
        return JUST_PRESSED;
    }
    return m_Raw[i] ? PRESSED : RELEASED;
}

bool Mouse::IsButtonPressed(int button) const noexcept {
    if (button < 0 || button >= static_cast<int>(kButtonCount)) {
        return false;
    }
    return m_Raw[static_cast<std::size_t>(button)];
}

bool Mouse::IsButtonJustPressed(int button) const noexcept {
    if (button < 0 || button >= static_cast<int>(kButtonCount)) {
        return false;
    }
    return m_JustPressed[static_cast<std::size_t>(button)];
}

bool Mouse::IsButtonReleased(int button) const noexcept { return !IsButtonPressed(button); }

bool Mouse::IsButtonJustReleased(int button) const noexcept {
    if (button < 0 || button >= static_cast<int>(kButtonCount)) {
        return false;
    }
    return m_JustReleased[static_cast<std::size_t>(button)];
}

Vec2 Mouse::GetPosition() const noexcept {
    return {static_cast<float>(m_PositionX), static_cast<float>(m_PositionY)};
}

Vec2 Mouse::GetPositionDelta() const noexcept { return m_PositionDelta; }

Vec2 Mouse::GetScrollDelta() const noexcept { return m_ScrollDelta; }

void Mouse::SetCursorMode(CursorMode mode) noexcept {
    if (m_Window != nullptr) {
        m_Window->SetCursorMode(mode);
    }
}

CursorMode Mouse::GetCursorMode() const noexcept {
    return m_Window != nullptr ? m_Window->GetCursorMode() : CursorMode::Normal;
}

} // namespace Engine
