#pragma once

#include <array>
#include <string>
#include <GLFW/glfw3.h>

namespace Engine {

class Gamepad {
public:
    Gamepad(int jid);
    ~Gamepad() = default;

    void Update();

    bool IsConnected() const { return m_Connected; }
    const std::string& GetName() const { return m_Name; }

    float GetAxis(int axis) const;
    bool IsButtonPressed(int button) const;
    bool IsButtonJustPressed(int button) const;
    bool IsButtonReleased(int button) const;
    bool IsButtonJustReleased(int button) const;

private:
    int m_Jid;
    bool m_Connected;
    std::string m_Name;
    std::array<float, GLFW_GAMEPAD_AXIS_LAST + 1> m_Axes;
    std::array<unsigned char, GLFW_GAMEPAD_BUTTON_LAST + 1> m_Buttons;
    std::array<unsigned char, GLFW_GAMEPAD_BUTTON_LAST + 1> m_PreviousButtons;
};
}
