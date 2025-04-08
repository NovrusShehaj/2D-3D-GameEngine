#include "Engine/Input/Keyboard.hpp"
#include <GLFW/glfw3.h>

namespace Engine {

Keyboard::Keyboard() {
    m_KeyStates.fill(RELEASED);
    m_PreviousKeyStates.fill(RELEASED);
}

void Keyboard::Update() {
    m_PreviousKeyStates = m_KeyStates;

    for (int i = 0; i < m_KeyStates.size(); ++i) {
        if (m_PreviousKeyStates[i] == PRESSED && m_KeyStates[i] == PRESSED) {
            m_KeyStates[i] = PRESSED;
        } else if (m_PreviousKeyStates[i] == RELEASED && m_KeyStates[i] == RELEASED) {
            m_KeyStates[i] = RELEASED;
        } else if (m_PreviousKeyStates[i] == RELEASED && m_KeyStates[i] == PRESSED) {
            m_KeyStates[i] = JUST_PRESSED;
        } else if (m_PreviousKeyStates[i] == PRESSED && m_KeyStates[i] == RELEASED) {
            m_KeyStates[i] = JUST_RELEASED;
        }
    }

    if (m_TextInputEnabled) {
        // Text input would normally be filled via GLFW char callback
    }
}

void Keyboard::SetKeyState(int key, int action) {
    if (key < 0 || key >= static_cast<int>(m_KeyStates.size())) return;

    if (action == GLFW_PRESS) {
        m_KeyStates[key] = PRESSED;
    } else if (action == GLFW_RELEASE) {
        m_KeyStates[key] = RELEASED;
    }
}

Keyboard::KeyState Keyboard::GetKeyState(int key) const {
    if (key < 0 || key >= static_cast<int>(m_KeyStates.size())) return RELEASED;
    return m_KeyStates[key];
}

bool Keyboard::IsKeyPressed(int key) const {
    return GetKeyState(key) == PRESSED;
}

bool Keyboard::IsKeyJustPressed(int key) const {
    return GetKeyState(key) == JUST_PRESSED;
}

bool Keyboard::IsKeyReleased(int key) const {
    return GetKeyState(key) == RELEASED;
}

bool Keyboard::IsKeyJustReleased(int key) const {
    return GetKeyState(key) == JUST_RELEASED;
}

void Keyboard::StartTextInput() {
    m_TextInputEnabled = true;
    m_TextInput.clear();
}

void Keyboard::StopTextInput() {
    m_TextInputEnabled = false;
}

const std::vector<char>& Keyboard::GetTextInput() const {
    return m_TextInput;
}

void Keyboard::ClearTextInput() {
    m_TextInput.clear();
}

bool Keyboard::IsTextInputEnabled() const {
    return m_TextInputEnabled;
}

void Keyboard::AppendTextInput(char c) {
    m_TextInput.push_back(c);
}

}
