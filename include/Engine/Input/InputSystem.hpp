#pragma once

#include "Keyboard.hpp"
#include "Mouse.hpp"
#include "Gamepad.hpp"
#include <GLFW/glfw3.h>
#include <memory>

namespace Engine {

class InputSystem {
public:
    InputSystem(GLFWwindow* window);
    ~InputSystem();

    void Update();

    // Access to input devices
    Keyboard& GetKeyboard() { return *m_Keyboard; }
    Mouse& GetMouse() { return *m_Mouse; }
    Gamepad& GetGamepad(int id = 0); // Default to first gamepad

    // Gamepad connection management
    void DetectGamepads();
    int GetConnectedGamepadCount() const { return m_ConnectedGamepads; }

private:
    GLFWwindow* m_Window;
    std::unique_ptr<Keyboard> m_Keyboard;
    std::unique_ptr<Mouse> m_Mouse;
    std::vector<std::unique_ptr<Gamepad>> m_Gamepads;
    int m_ConnectedGamepads = 0;

    // GLFW callback handlers
    static void KeyCallback(GLFWwindow* window, int key, int scancode, int action, int mods);
    static void MouseButtonCallback(GLFWwindow* window, int button, int action, int mods);
    static void CursorPosCallback(GLFWwindow* window, double xpos, double ypos);
    static void ScrollCallback(GLFWwindow* window, double xoffset, double yoffset);
    static void GamepadCallback(int jid, int event);
};
}
