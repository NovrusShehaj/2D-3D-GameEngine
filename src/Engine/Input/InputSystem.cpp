#include "Engine/Input/InputSystem.hpp"
#include "Engine/Core/Application.hpp"
#include <GLFW/glfw3.h>
#include <stdexcept>
#include <iostream> // For debug output

namespace Engine {

InputSystem::InputSystem(GLFWwindow* window) : m_Window(window) {
    if (!m_Window) {
        throw std::runtime_error("InputSystem created with null window pointer!");
    }

    // Verify window is valid
    if (glfwWindowShouldClose(m_Window)) {
        throw std::runtime_error("InputSystem created with invalid window!");
    }

    std::cout << "Creating InputSystem with window: " << m_Window << std::endl;

    m_Keyboard = std::make_unique<Keyboard>();
    m_Mouse = std::make_unique<Mouse>();

    // Initialize gamepads
    DetectGamepads();

    // Set GLFW callbacks
    glfwSetKeyCallback(m_Window, KeyCallback);
    glfwSetMouseButtonCallback(m_Window, MouseButtonCallback);
    glfwSetCursorPosCallback(m_Window, CursorPosCallback);
    glfwSetScrollCallback(m_Window, ScrollCallback);
    glfwSetJoystickCallback(GamepadCallback);
}

InputSystem::~InputSystem() {
    // Only remove callbacks if window still exists
    if (m_Window && !glfwWindowShouldClose(m_Window)) {
        glfwSetKeyCallback(m_Window, nullptr);
        glfwSetMouseButtonCallback(m_Window, nullptr);
        glfwSetCursorPosCallback(m_Window, nullptr);
        glfwSetScrollCallback(m_Window, nullptr);
    }
    glfwSetJoystickCallback(nullptr);
}

void InputSystem::Update() {
    // Verify window is still valid before updating
    if (!m_Window || glfwWindowShouldClose(m_Window)) {
        return;
    }

    m_Keyboard->Update();
    m_Mouse->Update();

    for (auto& gamepad : m_Gamepads) {
        if (gamepad) {
            gamepad->Update();
        }
    }
}

Gamepad& InputSystem::GetGamepad(int id) {
    if (id < 0 || id >= static_cast<int>(m_Gamepads.size()) || !m_Gamepads[id]) {
        throw std::runtime_error("Invalid gamepad ID");
    }
    return *m_Gamepads[id];
}

void InputSystem::DetectGamepads() {
    m_ConnectedGamepads = 0;
    m_Gamepads.clear();
    m_Gamepads.resize(GLFW_JOYSTICK_LAST + 1);

    for (int jid = 0; jid <= GLFW_JOYSTICK_LAST; ++jid) {
        if (glfwJoystickPresent(jid)) {
            if (glfwJoystickIsGamepad(jid)) {
                m_Gamepads[jid] = std::make_unique<Gamepad>(jid);
                m_ConnectedGamepads++;
                std::cout << "Gamepad connected: " << glfwGetGamepadName(jid)
                          << " (ID: " << jid << ")" << std::endl;
            }
        }
    }
}

// Static callback methods
void InputSystem::KeyCallback(GLFWwindow* window, int key, int scancode, int action, int mods) {
    if (auto* app = static_cast<Application*>(glfwGetWindowUserPointer(window))) {
        try {
            app->GetInputSystem().GetKeyboard().SetKeyState(key, action);
        } catch (const std::exception& e) {
            std::cerr << "KeyCallback error: " << e.what() << std::endl;
        }
    }
}

void InputSystem::MouseButtonCallback(GLFWwindow* window, int button, int action, int mods) {
    if (auto* app = static_cast<Application*>(glfwGetWindowUserPointer(window))) {
        try {
            app->GetInputSystem().GetMouse().SetButtonState(button, action);
        } catch (const std::exception& e) {
            std::cerr << "MouseButtonCallback error: " << e.what() << std::endl;
        }
    }
}

void InputSystem::CursorPosCallback(GLFWwindow* window, double xpos, double ypos) {
    if (auto* app = static_cast<Application*>(glfwGetWindowUserPointer(window))) {
        try {
            app->GetInputSystem().GetMouse().SetCursorPosition(xpos, ypos);
        } catch (const std::exception& e) {
            std::cerr << "CursorPosCallback error: " << e.what() << std::endl;
        }
    }
}

void InputSystem::ScrollCallback(GLFWwindow* window, double xoffset, double yoffset) {
    if (auto* app = static_cast<Application*>(glfwGetWindowUserPointer(window))) {
        try {
            app->GetInputSystem().GetMouse().SetScrollOffset(xoffset, yoffset);
        } catch (const std::exception& e) {
            std::cerr << "ScrollCallback error: " << e.what() << std::endl;
        }
    }
}

void InputSystem::GamepadCallback(int jid, int event) {
    if (event == GLFW_CONNECTED) {
        std::cout << "Gamepad connected: " << jid << std::endl;
    } else if (event == GLFW_DISCONNECTED) {
        std::cout << "Gamepad disconnected: " << jid << std::endl;
    }
}
} // namespace Engine
