// InputNames.cpp
//
// P12: stable text names for engine input codes (binding files, rebinding
// prompts). Generated from InputCodes.hpp; keep both in sync.
#include "Engine/Input/InputNames.hpp"

#include <cstddef>

namespace Engine {
namespace {

template <typename T> struct NameEntry {
    T value;
    const char *name;
};
constexpr NameEntry<Key> kKeyNames[] = {
    {Key::Space, "Space"},
    {Key::Apostrophe, "Apostrophe"},
    {Key::Comma, "Comma"},
    {Key::Minus, "Minus"},
    {Key::Period, "Period"},
    {Key::Slash, "Slash"},
    {Key::Num0, "Num0"},
    {Key::Num1, "Num1"},
    {Key::Num2, "Num2"},
    {Key::Num3, "Num3"},
    {Key::Num4, "Num4"},
    {Key::Num5, "Num5"},
    {Key::Num6, "Num6"},
    {Key::Num7, "Num7"},
    {Key::Num8, "Num8"},
    {Key::Num9, "Num9"},
    {Key::Semicolon, "Semicolon"},
    {Key::Equal, "Equal"},
    {Key::A, "A"},
    {Key::B, "B"},
    {Key::C, "C"},
    {Key::D, "D"},
    {Key::E, "E"},
    {Key::F, "F"},
    {Key::G, "G"},
    {Key::H, "H"},
    {Key::I, "I"},
    {Key::J, "J"},
    {Key::K, "K"},
    {Key::L, "L"},
    {Key::M, "M"},
    {Key::N, "N"},
    {Key::O, "O"},
    {Key::P, "P"},
    {Key::Q, "Q"},
    {Key::R, "R"},
    {Key::S, "S"},
    {Key::T, "T"},
    {Key::U, "U"},
    {Key::V, "V"},
    {Key::W, "W"},
    {Key::X, "X"},
    {Key::Y, "Y"},
    {Key::Z, "Z"},
    {Key::LeftBracket, "LeftBracket"},
    {Key::Backslash, "Backslash"},
    {Key::RightBracket, "RightBracket"},
    {Key::GraveAccent, "GraveAccent"},
    {Key::Escape, "Escape"},
    {Key::Enter, "Enter"},
    {Key::Tab, "Tab"},
    {Key::Backspace, "Backspace"},
    {Key::Insert, "Insert"},
    {Key::Delete, "Delete"},
    {Key::Right, "Right"},
    {Key::Left, "Left"},
    {Key::Down, "Down"},
    {Key::Up, "Up"},
    {Key::PageUp, "PageUp"},
    {Key::PageDown, "PageDown"},
    {Key::Home, "Home"},
    {Key::End, "End"},
    {Key::CapsLock, "CapsLock"},
    {Key::ScrollLock, "ScrollLock"},
    {Key::NumLock, "NumLock"},
    {Key::PrintScreen, "PrintScreen"},
    {Key::Pause, "Pause"},
    {Key::F1, "F1"},
    {Key::F2, "F2"},
    {Key::F3, "F3"},
    {Key::F4, "F4"},
    {Key::F5, "F5"},
    {Key::F6, "F6"},
    {Key::F7, "F7"},
    {Key::F8, "F8"},
    {Key::F9, "F9"},
    {Key::F10, "F10"},
    {Key::F11, "F11"},
    {Key::F12, "F12"},
    {Key::F13, "F13"},
    {Key::F14, "F14"},
    {Key::F15, "F15"},
    {Key::F16, "F16"},
    {Key::F17, "F17"},
    {Key::F18, "F18"},
    {Key::F19, "F19"},
    {Key::F20, "F20"},
    {Key::F21, "F21"},
    {Key::F22, "F22"},
    {Key::F23, "F23"},
    {Key::F24, "F24"},
    {Key::F25, "F25"},
    {Key::Kp0, "Kp0"},
    {Key::Kp1, "Kp1"},
    {Key::Kp2, "Kp2"},
    {Key::Kp3, "Kp3"},
    {Key::Kp4, "Kp4"},
    {Key::Kp5, "Kp5"},
    {Key::Kp6, "Kp6"},
    {Key::Kp7, "Kp7"},
    {Key::Kp8, "Kp8"},
    {Key::Kp9, "Kp9"},
    {Key::KpDecimal, "KpDecimal"},
    {Key::KpDivide, "KpDivide"},
    {Key::KpMultiply, "KpMultiply"},
    {Key::KpSubtract, "KpSubtract"},
    {Key::KpAdd, "KpAdd"},
    {Key::KpEnter, "KpEnter"},
    {Key::KpEqual, "KpEqual"},
    {Key::LeftShift, "LeftShift"},
    {Key::LeftControl, "LeftControl"},
    {Key::LeftAlt, "LeftAlt"},
    {Key::LeftSuper, "LeftSuper"},
    {Key::RightShift, "RightShift"},
    {Key::RightControl, "RightControl"},
    {Key::RightAlt, "RightAlt"},
    {Key::RightSuper, "RightSuper"},
    {Key::Menu, "Menu"},
};

constexpr NameEntry<MouseButton> kMouseButtonNames[] = {
    {MouseButton::Left, "Left"},
    {MouseButton::Right, "Right"},
    {MouseButton::Middle, "Middle"},
    {MouseButton::Button4, "Button4"},
    {MouseButton::Button5, "Button5"},
    {MouseButton::Button6, "Button6"},
    {MouseButton::Button7, "Button7"},
    {MouseButton::Button8, "Button8"},
};

constexpr NameEntry<GamepadButton> kGamepadButtonNames[] = {
    {GamepadButton::A, "A"},
    {GamepadButton::B, "B"},
    {GamepadButton::X, "X"},
    {GamepadButton::Y, "Y"},
    {GamepadButton::LeftBumper, "LeftBumper"},
    {GamepadButton::RightBumper, "RightBumper"},
    {GamepadButton::Back, "Back"},
    {GamepadButton::Start, "Start"},
    {GamepadButton::Guide, "Guide"},
    {GamepadButton::LeftThumb, "LeftThumb"},
    {GamepadButton::RightThumb, "RightThumb"},
    {GamepadButton::DpadUp, "DpadUp"},
    {GamepadButton::DpadRight, "DpadRight"},
    {GamepadButton::DpadDown, "DpadDown"},
    {GamepadButton::DpadLeft, "DpadLeft"},
};

constexpr NameEntry<GamepadAxis> kGamepadAxisNames[] = {
    {GamepadAxis::LeftX, "LeftX"},
    {GamepadAxis::LeftY, "LeftY"},
    {GamepadAxis::RightX, "RightX"},
    {GamepadAxis::RightY, "RightY"},
    {GamepadAxis::LeftTrigger, "LeftTrigger"},
    {GamepadAxis::RightTrigger, "RightTrigger"},
};

template <typename T, std::size_t N>
const char *Lookup(const NameEntry<T> (&table)[N], T value) noexcept {
    for (const auto &entry : table) {
        if (entry.value == value) {
            return entry.name;
        }
    }
    return "?";
}

template <typename T, std::size_t N>
bool Parse(const NameEntry<T> (&table)[N], std::string_view name, T &out) noexcept {
    for (const auto &entry : table) {
        if (name == entry.name) {
            out = entry.value;
            return true;
        }
    }
    return false;
}

struct KeyList {
    Key keys[sizeof(kKeyNames) / sizeof(kKeyNames[0])];
    constexpr KeyList() : keys() {
        for (std::size_t i = 0; i < sizeof(kKeyNames) / sizeof(kKeyNames[0]); ++i) {
            keys[i] = kKeyNames[i].value;
        }
    }
};

constexpr KeyList kAllKeys;

} // namespace

const char *ToString(Key key) noexcept { return Lookup(kKeyNames, key); }
const char *ToString(MouseButton button) noexcept { return Lookup(kMouseButtonNames, button); }
const char *ToString(GamepadButton button) noexcept { return Lookup(kGamepadButtonNames, button); }
const char *ToString(GamepadAxis axis) noexcept { return Lookup(kGamepadAxisNames, axis); }

bool ParseKey(std::string_view name, Key &out) noexcept { return Parse(kKeyNames, name, out); }
bool ParseMouseButton(std::string_view name, MouseButton &out) noexcept {
    return Parse(kMouseButtonNames, name, out);
}
bool ParseGamepadButton(std::string_view name, GamepadButton &out) noexcept {
    return Parse(kGamepadButtonNames, name, out);
}
bool ParseGamepadAxis(std::string_view name, GamepadAxis &out) noexcept {
    return Parse(kGamepadAxisNames, name, out);
}

const Key *GetAllKeys(std::size_t &count) noexcept {
    count = sizeof(kAllKeys.keys) / sizeof(kAllKeys.keys[0]);
    return kAllKeys.keys;
}

} // namespace Engine
