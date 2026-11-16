// Keyboard.cpp
// INPUT-001: correct held/edge transitions (old code copied current into
// previous and then compared them, making JUST_* unreachable).
// INPUT-003: bounded UTF-8 text with recorded, non-throwing errors.
#include "Engine/Input/Keyboard.hpp"

namespace Engine {

Keyboard::Keyboard() noexcept {
    m_Raw.fill(false);
    m_JustPressed.fill(false);
    m_JustReleased.fill(false);
    ClearTextInput();
}

void Keyboard::BeginFrame() noexcept {
    ClearTextInput();
    // Transient edges expire exactly once per frame, before polling (INPUT-001).
    m_JustPressed.fill(false);
    m_JustReleased.fill(false);
}

void Keyboard::Update() noexcept {
    // Per-frame finalize: all state changes already happened through event
    // ingress; expiration happens in BeginFrame before the next poll.
}

void Keyboard::SetKeyState(Key key, KeyAction action) noexcept {
    SetKeyState(static_cast<int>(key), static_cast<int>(action));
}

void Keyboard::SetKeyState(int key, int action) noexcept {
    if (key < 0 || key >= static_cast<int>(kKeyCount)) {
        return;
    }
    const std::size_t index = static_cast<std::size_t>(key);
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
    // Repeat and unknown actions are ignored (see header contract).
}

void Keyboard::OnFocusLost() noexcept {
    m_Raw.fill(false);
    m_JustPressed.fill(false);
    m_JustReleased.fill(false);
    StopTextInput();
    ClearTextInput();
}

Keyboard::KeyState Keyboard::GetKeyState(Key key) const noexcept {
    return GetKeyState(static_cast<int>(key));
}

bool Keyboard::IsKeyPressed(Key key) const noexcept { return IsKeyPressed(static_cast<int>(key)); }

bool Keyboard::IsKeyJustPressed(Key key) const noexcept {
    return IsKeyJustPressed(static_cast<int>(key));
}

bool Keyboard::IsKeyReleased(Key key) const noexcept {
    return IsKeyReleased(static_cast<int>(key));
}

bool Keyboard::IsKeyJustReleased(Key key) const noexcept {
    return IsKeyJustReleased(static_cast<int>(key));
}

Keyboard::KeyState Keyboard::GetKeyState(int key) const noexcept {
    if (key < 0 || key >= static_cast<int>(kKeyCount)) {
        return RELEASED;
    }
    const std::size_t i = static_cast<std::size_t>(key);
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

bool Keyboard::IsKeyPressed(int key) const noexcept {
    if (key < 0 || key >= static_cast<int>(kKeyCount))
        return false;
    return m_Raw[static_cast<std::size_t>(key)];
}

bool Keyboard::IsKeyJustPressed(int key) const noexcept {
    if (key < 0 || key >= static_cast<int>(kKeyCount))
        return false;
    return m_JustPressed[static_cast<std::size_t>(key)];
}

bool Keyboard::IsKeyReleased(int key) const noexcept { return !IsKeyPressed(key); }

bool Keyboard::IsKeyJustReleased(int key) const noexcept {
    if (key < 0 || key >= static_cast<int>(kKeyCount))
        return false;
    return m_JustReleased[static_cast<std::size_t>(key)];
}

void Keyboard::StartTextInput() noexcept {
    m_TextInputEnabled = true;
    m_TextInput.clear();
    m_TextOverflowed = false;
    m_TextHadInvalidScalar = false;
}

void Keyboard::StopTextInput() noexcept { m_TextInputEnabled = false; }

bool Keyboard::IsTextInputEnabled() const noexcept { return m_TextInputEnabled; }

const std::vector<char> &Keyboard::GetTextInput() const noexcept { return m_TextInput; }

void Keyboard::ClearTextInput() noexcept {
    m_TextInput.clear();
    m_TextOverflowed = false;
    m_TextHadInvalidScalar = false;
}

void Keyboard::AppendTextInput(unsigned int codepoint) noexcept {
    if (!m_TextInputEnabled) {
        return; // INPUT-003: appending while disabled is rejected.
    }
    // Unicode scalar validation (INPUT-003): reject surrogates and > U+10FFFF.
    if (codepoint > 0x10FFFFu || (codepoint >= 0xD800u && codepoint <= 0xDFFFu)) {
        m_TextHadInvalidScalar = true;
        return;
    }

    unsigned char encoded[4];
    std::size_t length = 0;
    if (codepoint <= 0x7Fu) {
        encoded[length++] = static_cast<unsigned char>(codepoint);
    } else if (codepoint <= 0x7FFu) {
        encoded[length++] = static_cast<unsigned char>(0xC0u | (codepoint >> 6));
        encoded[length++] = static_cast<unsigned char>(0x80u | (codepoint & 0x3Fu));
    } else if (codepoint <= 0xFFFFu) {
        encoded[length++] = static_cast<unsigned char>(0xE0u | (codepoint >> 12));
        encoded[length++] = static_cast<unsigned char>(0x80u | ((codepoint >> 6) & 0x3Fu));
        encoded[length++] = static_cast<unsigned char>(0x80u | (codepoint & 0x3Fu));
    } else {
        encoded[length++] = static_cast<unsigned char>(0xF0u | (codepoint >> 18));
        encoded[length++] = static_cast<unsigned char>(0x80u | ((codepoint >> 12) & 0x3Fu));
        encoded[length++] = static_cast<unsigned char>(0x80u | ((codepoint >> 6) & 0x3Fu));
        encoded[length++] = static_cast<unsigned char>(0x80u | (codepoint & 0x3Fu));
    }

    // Bounded growth (INPUT-003): the old vector grew until explicitly cleared.
    if (m_TextInput.size() + length > kMaxTextInput) {
        m_TextOverflowed = true;
        return;
    }
    try {
        m_TextInput.insert(m_TextInput.end(), reinterpret_cast<const char *>(encoded),
                           reinterpret_cast<const char *>(encoded) + length);
    } catch (...) {
        m_TextOverflowed = true;
    }
}

bool Keyboard::TextOverflowed() const noexcept { return m_TextOverflowed; }

bool Keyboard::TextHadInvalidScalar() const noexcept { return m_TextHadInvalidScalar; }

} // namespace Engine
