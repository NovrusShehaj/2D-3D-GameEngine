// Keyboard.hpp
//
// Keyboard state (INPUT-001/INPUT-003).
//
// Contract:
//  * Held state and per-frame edge flags are separate: a press and release
//    inside one polled frame yields IsKeyJustPressed()==true for that frame
//    and IsKeyPressed()==false on the next Update. Edges never persist
//    beyond their frame.
//  * IsKeyPressed() includes the frame in which the key was first pressed.
//  * SetKeyState() takes KeyAction values; repeat and unknown actions are
//    ignored so edges stay exact. Raw integer codes remain for compatibility.
//  * Text input is UTF-8, bounded to kMaxTextInput bytes per frame.
//    Invalid Unicode scalars and overflow are recorded (TextOverflowed()/
//    TextHadInvalidScalar()) instead of corrupting the buffer. Append while
//    disabled is rejected. Appending never throws and never grows unbounded.
#pragma once

#include "InputCodes.hpp"

#include <array>
#include <cstddef>
#include <vector>

namespace Engine {

class Keyboard {
  public:
    enum KeyState { RELEASED = 0, PRESSED, JUST_PRESSED, JUST_RELEASED };

    static constexpr std::size_t kKeyCount = 512;
    static constexpr std::size_t kMaxTextInput = 4096;

    Keyboard() noexcept;

    Keyboard(const Keyboard &) = delete;
    Keyboard &operator=(const Keyboard &) = delete;

    // Frame phases (INPUT-001): BeginFrame expires last frame's edge flags
    // (call before polling events); Update is a per-frame finalize kept for
    // API stability. Edges set during polling stay visible until the next
    // BeginFrame, so user code sees them during its Update.
    void BeginFrame() noexcept;
    void Update() noexcept;

    // Platform event ingress; contains no allocation and never throws.
    void SetKeyState(Key key, KeyAction action) noexcept;
    void SetKeyState(int key, int action) noexcept; // Compatibility overload.
    void OnFocusLost() noexcept;                    // INPUT-001: release/reset on focus loss.

    KeyState GetKeyState(Key key) const noexcept;
    bool IsKeyPressed(Key key) const noexcept;
    bool IsKeyJustPressed(Key key) const noexcept;
    bool IsKeyReleased(Key key) const noexcept;
    bool IsKeyJustReleased(Key key) const noexcept;

    // Compatibility overloads for one 0.x release. Prefer Key above.
    KeyState GetKeyState(int key) const noexcept;
    bool IsKeyPressed(int key) const noexcept;
    bool IsKeyJustPressed(int key) const noexcept;
    bool IsKeyReleased(int key) const noexcept;
    bool IsKeyJustReleased(int key) const noexcept;

    // Bounded UTF-8 text input (INPUT-003).
    void StartTextInput() noexcept; // Enables and clears the buffer.
    void StopTextInput() noexcept;
    bool IsTextInputEnabled() const noexcept;
    const std::vector<char> &
    GetTextInput() const noexcept; // UTF-8 bytes; invalidated by BeginFrame/Clear.
    void ClearTextInput() noexcept;
    // Encodes one Unicode scalar value to UTF-8; invalid scalars and
    // overflow are recorded, never thrown.
    void AppendTextInput(unsigned int codepoint) noexcept;
    bool TextOverflowed() const noexcept;       // A bounded drop occurred.
    bool TextHadInvalidScalar() const noexcept; // At least one invalid codepoint.

  private:
    std::array<bool, kKeyCount> m_Raw{};          // Held state.
    std::array<bool, kKeyCount> m_JustPressed{};  // Cleared each Update.
    std::array<bool, kKeyCount> m_JustReleased{}; // Cleared each Update.
    std::vector<char> m_TextInput;                // UTF-8 bytes, bounded.
    bool m_TextInputEnabled = false;
    bool m_TextOverflowed = false;
    bool m_TextHadInvalidScalar = false;
};

} // namespace Engine
