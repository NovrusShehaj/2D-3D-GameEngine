// InputNames.hpp
//
// P12: stable, case-sensitive text names for engine input codes. Names are the
// enumerator spellings in InputCodes.hpp ("Space", "LeftShift", "DpadUp",
// "LeftX"). They are used by binding files and rebinding prompts, so renaming
// an enumerator is a binding-file compatibility break.
//
// Contract:
//  * ToString returns a static string; unknown/out-of-range values return "?".
//  * Parse* returns false and leaves `out` unchanged for unknown names.
//  * GetAllKeys lists every named Key (excluding Key::Unknown) in enum order.
#pragma once

#include "InputCodes.hpp"

#include <cstddef>
#include <string_view>

namespace Engine {

const char *ToString(Key key) noexcept;
const char *ToString(MouseButton button) noexcept;
const char *ToString(GamepadButton button) noexcept;
const char *ToString(GamepadAxis axis) noexcept;

bool ParseKey(std::string_view name, Key &out) noexcept;
bool ParseMouseButton(std::string_view name, MouseButton &out) noexcept;
bool ParseGamepadButton(std::string_view name, GamepadButton &out) noexcept;
bool ParseGamepadAxis(std::string_view name, GamepadAxis &out) noexcept;

// Every named key, for rebinding capture and diagnostics.
const Key *GetAllKeys(std::size_t &count) noexcept;

} // namespace Engine
