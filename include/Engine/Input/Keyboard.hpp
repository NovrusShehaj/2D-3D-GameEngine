#pragma once

#include <array>
#include <functional>
#include <vector>

namespace Engine {

class Keyboard {
public:
    enum KeyState {
        RELEASED = 0,
        PRESSED,
        JUST_PRESSED,
        JUST_RELEASED
    };

    Keyboard();
    ~Keyboard() = default;

    void Update();
    void SetKeyState(int key, int action);

    KeyState GetKeyState(int key) const;
    bool IsKeyPressed(int key) const;
    bool IsKeyJustPressed(int key) const;
    bool IsKeyReleased(int key) const;
    bool IsKeyJustReleased(int key) const;

    // For text input
    void StartTextInput();
    void StopTextInput();
    const std::vector<char>& GetTextInput() const;
    void ClearTextInput();
    bool IsTextInputEnabled() const;
    void AppendTextInput(char c);

private:
    std::array<KeyState, 512> m_KeyStates;
    std::array<KeyState, 512> m_PreviousKeyStates;
    std::vector<char> m_TextInput;
    bool m_TextInputEnabled = false;
};
}
