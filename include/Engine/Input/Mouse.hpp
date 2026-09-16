// Mouse.hpp
//
// Mouse state (INPUT-001).
//
// Frame contract (must be driven by InputSystem):
//  * BeginFrame()  — expires last frame's JUST_* edges and snapshots the
//    cursor position; call before polling events.
//  * EndFrame()    — finalizes the position delta and publishes accumulated
//    scroll; call after polling events, before user Update.
//  * Edges never persist beyond their frame; scroll from multiple events in
//    one frame accumulates instead of overwriting (the old code overwrote).
//  * The initial cursor position is sampled once so the first delta is sane.
//  * Cursor mode applies to the owning window recorded at construction, not
//    to "whatever context is current" (the old behavior).
#pragma once

#include <array>
#include <cstddef>
#include <glm/glm.hpp>

struct GLFWwindow;

namespace Engine {

class Mouse {
public:
    enum ButtonState {
        RELEASED = 0,
        PRESSED,
        JUST_PRESSED,
        JUST_RELEASED
    };

    static constexpr std::size_t kButtonCount = 8;

    explicit Mouse(GLFWwindow* owningWindow) noexcept;

    Mouse(const Mouse&) = delete;
    Mouse& operator=(const Mouse&) = delete;

    void BeginFrame() noexcept;
    void EndFrame() noexcept;

    // GLFW event ingress; never throws, never allocates.
    void SetButtonState(int button, int action) noexcept;
    void SetCursorPosition(double xpos, double ypos) noexcept;
    void SetScrollOffset(double xoffset, double yoffset) noexcept;
    void OnFocusLost() noexcept; // INPUT-001: reset transients on focus loss.

    ButtonState GetButtonState(int button) const noexcept;
    bool IsButtonPressed(int button) const noexcept;      // Held incl. first frame.
    bool IsButtonJustPressed(int button) const noexcept;  // Edge frame only.
    bool IsButtonReleased(int button) const noexcept;
    bool IsButtonJustReleased(int button) const noexcept;

    glm::vec2 GetPosition() const noexcept;
    glm::vec2 GetPositionDelta() const noexcept; // Published by EndFrame().
    glm::vec2 GetScrollDelta() const noexcept;   // Accumulated; published by EndFrame().

    // mode: GLFW_CURSOR_NORMAL / GLFW_CURSOR_HIDDEN / GLFW_CURSOR_DISABLED.
    void SetCursorMode(int mode) noexcept;

private:
    std::array<bool, kButtonCount> m_Raw{};
    std::array<bool, kButtonCount> m_JustPressed{};
    std::array<bool, kButtonCount> m_JustReleased{};
    glm::dvec2 m_Position{0.0, 0.0};
    glm::dvec2 m_PreviousPosition{0.0, 0.0};
    glm::vec2 m_PositionDelta{0.0f, 0.0f};
    glm::vec2 m_ScrollDelta{0.0f, 0.0f};
    glm::dvec2 m_ScrollAccum{0.0, 0.0};
    GLFWwindow* m_OwningWindow = nullptr; // Borrowed; set by InputSystem.
};

} // namespace Engine
