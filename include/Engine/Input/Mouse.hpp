// Mouse.hpp
//
// Mouse state (INPUT-001/P05). The public API uses engine button/cursor enums
// and Vec2; platform and math-library types stay out of this header.
#pragma once

#include "Engine/Math/Vec2.hpp"
#include "InputCodes.hpp"

#include <array>
#include <cstddef>

namespace Engine {

class Window;

class Mouse {
  public:
    enum ButtonState { RELEASED = 0, PRESSED, JUST_PRESSED, JUST_RELEASED };

    static constexpr std::size_t kButtonCount = 8;

    explicit Mouse(Window *owningWindow) noexcept;

    Mouse(const Mouse &) = delete;
    Mouse &operator=(const Mouse &) = delete;

    void BeginFrame() noexcept;
    void EndFrame() noexcept;

    void SetButtonState(MouseButton button, KeyAction action) noexcept;
    void SetButtonState(int button, int action) noexcept; // Compatibility overload.
    void SetCursorPosition(double xpos, double ypos) noexcept;
    void SetScrollOffset(double xoffset, double yoffset) noexcept;
    void OnFocusLost() noexcept;

    ButtonState GetButtonState(MouseButton button) const noexcept;
    bool IsButtonPressed(MouseButton button) const noexcept;
    bool IsButtonJustPressed(MouseButton button) const noexcept;
    bool IsButtonReleased(MouseButton button) const noexcept;
    bool IsButtonJustReleased(MouseButton button) const noexcept;

    // Compatibility overloads for one 0.x release. Prefer MouseButton above.
    ButtonState GetButtonState(int button) const noexcept;
    bool IsButtonPressed(int button) const noexcept;
    bool IsButtonJustPressed(int button) const noexcept;
    bool IsButtonReleased(int button) const noexcept;
    bool IsButtonJustReleased(int button) const noexcept;

    Vec2 GetPosition() const noexcept;
    Vec2 GetPositionDelta() const noexcept;
    Vec2 GetScrollDelta() const noexcept;

    void SetCursorMode(CursorMode mode) noexcept;
    CursorMode GetCursorMode() const noexcept;

  private:
    std::array<bool, kButtonCount> m_Raw{};
    std::array<bool, kButtonCount> m_JustPressed{};
    std::array<bool, kButtonCount> m_JustReleased{};
    double m_PositionX = 0.0;
    double m_PositionY = 0.0;
    double m_PreviousX = 0.0;
    double m_PreviousY = 0.0;
    Vec2 m_PositionDelta{};
    Vec2 m_ScrollDelta{};
    double m_ScrollAccumX = 0.0;
    double m_ScrollAccumY = 0.0;
    Window *m_Window = nullptr; // Borrowed; set by InputSystem.
};

} // namespace Engine
