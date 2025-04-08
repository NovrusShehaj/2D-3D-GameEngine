#pragma once

#include <glm/glm.hpp>
#include <array>

namespace Engine {

class Mouse {
public:
    enum ButtonState {
        RELEASED = 0,
        PRESSED,
        JUST_PRESSED,
        JUST_RELEASED
    };

    Mouse();
    ~Mouse() = default;

    void Update();
    void SetButtonState(int button, int action);
    void SetCursorPosition(double xpos, double ypos);
    void SetScrollOffset(double xoffset, double yoffset);

    ButtonState GetButtonState(int button) const;
    bool IsButtonPressed(int button) const;
    bool IsButtonJustPressed(int button) const;
    bool IsButtonReleased(int button) const;
    bool IsButtonJustReleased(int button) const;

    const glm::vec2& GetPosition() const { return m_Position; }
    const glm::vec2& GetPositionDelta() const { return m_PositionDelta; }
    const glm::vec2& GetScrollDelta() const { return m_ScrollDelta; }

    void SetCursorMode(int mode); // GLFW_CURSOR_NORMAL, GLFW_CURSOR_HIDDEN, GLFW_CURSOR_DISABLED

private:
    std::array<ButtonState, 8> m_ButtonStates;
    std::array<ButtonState, 8> m_PreviousButtonStates;
    glm::vec2 m_Position;
    glm::vec2 m_PreviousPosition;
    glm::vec2 m_PositionDelta;
    glm::vec2 m_ScrollDelta;
};
}
