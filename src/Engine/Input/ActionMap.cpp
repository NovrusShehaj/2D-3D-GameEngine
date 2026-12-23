// ActionMap.cpp
// P12: action evaluation, latching, rebinding capture, and binding files.
#include "Engine/Input/ActionMap.hpp"

#include "Engine/Assets/CheckedValue.hpp"
#include "Engine/Assets/JsonAsset.hpp"
#include "Engine/Core/Log.hpp"
#include "Engine/Input/Gamepad.hpp"
#include "Engine/Input/InputNames.hpp"
#include "Engine/Input/InputSystem.hpp"
#include "Engine/Input/Keyboard.hpp"
#include "Engine/Input/Mouse.hpp"

#include <algorithm>
#include <cmath>
#include <iomanip>
#include <locale>
#include <sstream>
#include <stdexcept>
#include <utility>

namespace Engine {
namespace {

bool ValidActionName(std::string_view name) noexcept {
    if (name.empty() || name.size() > 32) {
        return false;
    }
    for (const char character : name) {
        const bool ok = (character >= 'a' && character <= 'z') ||
                        (character >= 'A' && character <= 'Z') ||
                        (character >= '0' && character <= '9') || character == '_' ||
                        character == '.' || character == '-';
        if (!ok) {
            return false;
        }
    }
    return true;
}

bool ValidDeadZone(float deadZone) noexcept {
    return std::isfinite(deadZone) && deadZone >= 0.0f && deadZone <= 0.95f;
}

float ApplyDeadZone(float value, float deadZone) noexcept {
    if (!std::isfinite(value)) {
        return 0.0f;
    }
    const float magnitude = std::fabs(value);
    if (magnitude <= deadZone) {
        return 0.0f;
    }
    const float scaled = std::min(1.0f, (magnitude - deadZone) / (1.0f - deadZone));
    return value < 0.0f ? -scaled : scaled;
}

const char *DeviceName(BindingDevice device) noexcept {
    switch (device) {
    case BindingDevice::Key:
        return "Key";
    case BindingDevice::MouseButton:
        return "MouseButton";
    case BindingDevice::GamepadButton:
        return "GamepadButton";
    case BindingDevice::GamepadAxis:
        return "GamepadAxis";
    }
    return "?";
}

bool ParseDevice(std::string_view name, BindingDevice &out) noexcept {
    for (BindingDevice device : {BindingDevice::Key, BindingDevice::MouseButton,
                                 BindingDevice::GamepadButton, BindingDevice::GamepadAxis}) {
        if (name == DeviceName(device)) {
            out = device;
            return true;
        }
    }
    return false;
}

const char *CodeName(const InputBinding &binding) noexcept {
    switch (binding.device) {
    case BindingDevice::Key:
        return ToString(static_cast<Key>(binding.code));
    case BindingDevice::MouseButton:
        return ToString(static_cast<MouseButton>(binding.code));
    case BindingDevice::GamepadButton:
        return ToString(static_cast<GamepadButton>(binding.code));
    case BindingDevice::GamepadAxis:
        return ToString(static_cast<GamepadAxis>(binding.code));
    }
    return "?";
}

bool ParseCode(BindingDevice device, std::string_view name, int &code) noexcept {
    switch (device) {
    case BindingDevice::Key: {
        Key key = Key::Unknown;
        if (!ParseKey(name, key)) {
            return false;
        }
        code = static_cast<int>(key);
        return true;
    }
    case BindingDevice::MouseButton: {
        MouseButton button = MouseButton::Left;
        if (!ParseMouseButton(name, button)) {
            return false;
        }
        code = static_cast<int>(button);
        return true;
    }
    case BindingDevice::GamepadButton: {
        GamepadButton button = GamepadButton::A;
        if (!ParseGamepadButton(name, button)) {
            return false;
        }
        code = static_cast<int>(button);
        return true;
    }
    case BindingDevice::GamepadAxis: {
        GamepadAxis axis = GamepadAxis::LeftX;
        if (!ParseGamepadAxis(name, axis)) {
            return false;
        }
        code = static_cast<int>(axis);
        return true;
    }
    }
    return false;
}

std::string Number(float value) {
    std::ostringstream stream;
    stream.imbue(std::locale::classic());
    stream << std::setprecision(9) << value;
    return stream.str();
}

constexpr std::uint32_t Mask(ActionId id) noexcept { return 1u << id; }

} // namespace

// ---------------------------------------------------------------------------
// InputBinding
// ---------------------------------------------------------------------------

InputBinding InputBinding::FromKey(Key key, float scale) noexcept {
    return {BindingDevice::Key, static_cast<int>(key), scale};
}
InputBinding InputBinding::FromMouse(MouseButton button, float scale) noexcept {
    return {BindingDevice::MouseButton, static_cast<int>(button), scale};
}
InputBinding InputBinding::FromGamepadButton(GamepadButton button, float scale) noexcept {
    return {BindingDevice::GamepadButton, static_cast<int>(button), scale};
}
InputBinding InputBinding::FromGamepadAxis(GamepadAxis axis, float scale) noexcept {
    return {BindingDevice::GamepadAxis, static_cast<int>(axis), scale};
}

bool InputBinding::IsValid() const noexcept {
    if (!std::isfinite(scale) || scale == 0.0f || std::fabs(scale) > 1.0f) {
        return false;
    }
    switch (device) {
    case BindingDevice::Key:
        return code >= 0 && code < static_cast<int>(Keyboard::kKeyCount) &&
               std::string_view(ToString(static_cast<Key>(code))) != "?";
    case BindingDevice::MouseButton:
        return Engine::IsValid(static_cast<MouseButton>(code));
    case BindingDevice::GamepadButton:
        return Engine::IsValid(static_cast<GamepadButton>(code));
    case BindingDevice::GamepadAxis:
        return Engine::IsValid(static_cast<GamepadAxis>(code));
    }
    return false;
}

std::string InputBinding::GetLabel() const {
    std::string label;
    switch (device) {
    case BindingDevice::Key:
        label = CodeName(*this);
        break;
    case BindingDevice::MouseButton:
        label = std::string("Mouse ") + CodeName(*this);
        break;
    case BindingDevice::GamepadButton:
        label = std::string("Pad ") + CodeName(*this);
        break;
    case BindingDevice::GamepadAxis:
        label = std::string("Pad ") + CodeName(*this) + (scale < 0.0f ? "-" : "+");
        break;
    }
    return label;
}

bool InputBinding::SameInput(const InputBinding &other) const noexcept {
    if (device != other.device || code != other.code) {
        return false;
    }
    if (device == BindingDevice::GamepadAxis) {
        return (scale < 0.0f) == (other.scale < 0.0f);
    }
    return true;
}

// ---------------------------------------------------------------------------
// ActionFrame / ActionLatch
// ---------------------------------------------------------------------------

std::int8_t ActionFrame::Quantize(float value) noexcept {
    if (!std::isfinite(value)) {
        return 0;
    }
    const float clamped = std::clamp(value, -1.0f, 1.0f);
    return static_cast<std::int8_t>(std::lround(clamped * 127.0f));
}

float ActionFrame::GetValue(ActionId id) const noexcept {
    return static_cast<float>(GetRawValue(id)) / 127.0f;
}

std::int8_t ActionFrame::GetRawValue(ActionId id) const noexcept {
    return id < kMaxActions ? m_Values[id] : std::int8_t{0};
}

void ActionFrame::Set(ActionId id, bool down, bool pressed, bool released,
                      std::int8_t rawValue) noexcept {
    if (id >= kMaxActions) {
        return;
    }
    const std::uint32_t mask = Mask(id);
    m_Down = down ? (m_Down | mask) : (m_Down & ~mask);
    m_Pressed = pressed ? (m_Pressed | mask) : (m_Pressed & ~mask);
    m_Released = released ? (m_Released | mask) : (m_Released & ~mask);
    m_Values[id] = rawValue;
}

void ActionFrame::SetRawValue(ActionId id, std::int8_t rawValue) noexcept {
    if (id < kMaxActions) {
        m_Values[id] = rawValue;
    }
}

void ActionLatch::Push(const ActionFrame &frame) noexcept {
    m_Latest = frame;
    m_PendingPressed |= frame.GetPressedBits();
    m_PendingReleased |= frame.GetReleasedBits();
}

ActionFrame ActionLatch::Consume() noexcept {
    ActionFrame result = m_Latest;
    result.SetBits(m_Latest.GetDownBits(), m_PendingPressed, m_PendingReleased);
    m_PendingPressed = 0;
    m_PendingReleased = 0;
    return result;
}

void ActionLatch::Reset() noexcept {
    m_Latest.Clear();
    m_PendingPressed = 0;
    m_PendingReleased = 0;
}

// ---------------------------------------------------------------------------
// ActionMap: declaration and bindings
// ---------------------------------------------------------------------------

ActionId ActionMap::AddAction(std::string name, ActionType type, float deadZone) {
    if (!ValidActionName(name)) {
        throw std::invalid_argument("action name must be 1-32 characters of [A-Za-z0-9_.-]");
    }
    if (Find(name) != kInvalidAction) {
        throw std::invalid_argument("duplicate action name: " + name);
    }
    if (!ValidDeadZone(deadZone)) {
        throw std::invalid_argument("action dead zone must be in [0, 0.95]");
    }
    if (m_Actions.size() >= ActionFrame::kMaxActions) {
        throw std::invalid_argument("too many actions");
    }
    Action action;
    action.name = std::move(name);
    action.type = type;
    action.deadZone = deadZone;
    m_Actions.push_back(std::move(action));
    return static_cast<ActionId>(m_Actions.size() - 1);
}

ActionId ActionMap::Find(std::string_view name) const noexcept {
    for (std::size_t i = 0; i < m_Actions.size(); ++i) {
        if (m_Actions[i].name == name) {
            return static_cast<ActionId>(i);
        }
    }
    return kInvalidAction;
}

const ActionMap::Action &ActionMap::Get(ActionId id) const {
    if (id >= m_Actions.size()) {
        throw std::out_of_range("invalid action id");
    }
    return m_Actions[id];
}

ActionMap::Action &ActionMap::Get(ActionId id) {
    if (id >= m_Actions.size()) {
        throw std::out_of_range("invalid action id");
    }
    return m_Actions[id];
}

const std::string &ActionMap::GetName(ActionId id) const { return Get(id).name; }
ActionType ActionMap::GetType(ActionId id) const { return Get(id).type; }

bool ActionMap::AddBinding(ActionId id, InputBinding binding) {
    if (id >= m_Actions.size() || !binding.IsValid()) {
        return false;
    }
    auto &bindings = m_Actions[id].bindings;
    for (const InputBinding &existing : bindings) {
        if (existing.SameInput(binding)) {
            return false;
        }
    }
    bindings.push_back(binding);
    return true;
}

bool ActionMap::SetBindings(ActionId id, std::vector<InputBinding> bindings) {
    if (id >= m_Actions.size()) {
        return false;
    }
    for (std::size_t i = 0; i < bindings.size(); ++i) {
        if (!bindings[i].IsValid()) {
            return false;
        }
        for (std::size_t j = 0; j < i; ++j) {
            if (bindings[i].SameInput(bindings[j])) {
                return false;
            }
        }
    }
    m_Actions[id].bindings = std::move(bindings);
    return true;
}

bool ActionMap::ClearBindings(ActionId id) {
    if (id >= m_Actions.size()) {
        return false;
    }
    m_Actions[id].bindings.clear();
    return true;
}

const std::vector<InputBinding> &ActionMap::GetBindings(ActionId id) const {
    return Get(id).bindings;
}

bool ActionMap::SetDeadZone(ActionId id, float deadZone) {
    if (id >= m_Actions.size() || !ValidDeadZone(deadZone)) {
        return false;
    }
    m_Actions[id].deadZone = deadZone;
    return true;
}

float ActionMap::GetDeadZone(ActionId id) const { return Get(id).deadZone; }

// ---------------------------------------------------------------------------
// ActionMap: evaluation
// ---------------------------------------------------------------------------

ActionMap::DeviceSample ActionMap::Sample(const InputBinding &binding, float deadZone,
                                          const Keyboard *keyboard, const Mouse *mouse,
                                          const Gamepad *gamepad) const noexcept {
    DeviceSample sample;
    switch (binding.device) {
    case BindingDevice::Key:
        if (keyboard != nullptr) {
            const Key key = static_cast<Key>(binding.code);
            sample.down = keyboard->IsKeyPressed(key);
            sample.justPressed = keyboard->IsKeyJustPressed(key);
            sample.justReleased = keyboard->IsKeyJustReleased(key);
        }
        sample.value = sample.down ? 1.0f : 0.0f;
        break;
    case BindingDevice::MouseButton:
        if (mouse != nullptr) {
            const MouseButton button = static_cast<MouseButton>(binding.code);
            sample.down = mouse->IsButtonPressed(button);
            sample.justPressed = mouse->IsButtonJustPressed(button);
            sample.justReleased = mouse->IsButtonJustReleased(button);
        }
        sample.value = sample.down ? 1.0f : 0.0f;
        break;
    case BindingDevice::GamepadButton:
        if (gamepad != nullptr && gamepad->IsConnected()) {
            const GamepadButton button = static_cast<GamepadButton>(binding.code);
            sample.down = gamepad->IsButtonPressed(button);
            sample.justPressed = gamepad->IsButtonJustPressed(button);
            sample.justReleased = gamepad->IsButtonJustReleased(button);
        }
        sample.value = sample.down ? 1.0f : 0.0f;
        break;
    case BindingDevice::GamepadAxis:
        if (gamepad != nullptr && gamepad->IsConnected()) {
            sample.value =
                ApplyDeadZone(gamepad->GetAxis(static_cast<GamepadAxis>(binding.code)), deadZone);
        }
        break;
    }
    return sample;
}

bool ActionMap::IsSuppressed(ActionId id, const InputBinding &binding) const noexcept {
    for (const Suppression &suppression : m_Suppressed) {
        if (suppression.action == id && suppression.binding.SameInput(binding)) {
            return true;
        }
    }
    return false;
}

void ActionMap::ReleaseSuppressions(const Keyboard *keyboard, const Mouse *mouse,
                                    const Gamepad *gamepad) noexcept {
    for (std::size_t i = 0; i < m_Suppressed.size();) {
        const Suppression &suppression = m_Suppressed[i];
        const float deadZone =
            suppression.action < m_Actions.size() ? m_Actions[suppression.action].deadZone : 0.0f;
        const DeviceSample sample = Sample(suppression.binding, deadZone, keyboard, mouse, gamepad);
        const bool held = suppression.binding.device == BindingDevice::GamepadAxis
                              ? sample.value * suppression.binding.scale >= kPressThreshold * 0.5f
                              : sample.down;
        if (!held) {
            m_Suppressed.erase(m_Suppressed.begin() + static_cast<std::ptrdiff_t>(i));
        } else {
            ++i;
        }
    }
}

const ActionFrame &ActionMap::Update(InputSystem &input) {
    return Update(&input.GetKeyboard(), &input.GetMouse(),
                  m_GamepadId < 0 ? input.GetFirstGamepad() : input.GetGamepad(m_GamepadId));
}

const ActionFrame &ActionMap::Update(const Keyboard *keyboard, const Mouse *mouse,
                                     const Gamepad *gamepad) {
    m_Frame.Clear();

    if (m_RebindStatus == RebindStatus::Listening) {
        CaptureRebind(keyboard, mouse, gamepad);
        for (Action &action : m_Actions) {
            action.previousDown = false;
        }
    } else {
        ReleaseSuppressions(keyboard, mouse, gamepad);
        for (std::size_t index = 0; index < m_Actions.size(); ++index) {
            Action &action = m_Actions[index];
            const ActionId id = static_cast<ActionId>(index);
            float value = 0.0f;
            bool held = false;
            bool anyJustPressed = false;
            bool anyRepressed = false;
            for (const InputBinding &binding : action.bindings) {
                if (IsSuppressed(id, binding)) {
                    continue;
                }
                const DeviceSample sample =
                    Sample(binding, action.deadZone, keyboard, mouse, gamepad);
                anyJustPressed = anyJustPressed || sample.justPressed;
                anyRepressed =
                    anyRepressed || (sample.down && sample.justPressed && sample.justReleased);
                if (action.type == ActionType::Button) {
                    float contribution = sample.value;
                    if (binding.device == BindingDevice::GamepadAxis) {
                        contribution =
                            std::max(0.0f, sample.value * (binding.scale < 0.0f ? -1.0f : 1.0f));
                    }
                    value = std::max(value, contribution);
                    held = held || sample.down || contribution >= kPressThreshold;
                } else {
                    value += sample.value * binding.scale;
                }
            }
            if (action.type == ActionType::Axis) {
                value = std::clamp(value, -1.0f, 1.0f);
            }
            const std::int8_t raw = ActionFrame::Quantize(value);
            const bool down = action.type == ActionType::Button
                                  ? held
                                  : std::abs(static_cast<int>(raw)) >=
                                        static_cast<int>(std::lround(kPressThreshold * 127.0f));
            const bool tap = !action.previousDown && !down && anyJustPressed;
            // A held binding released and pressed again inside one frame.
            const bool repress = action.previousDown && down && anyRepressed;
            const bool pressed = (!action.previousDown && down) || tap || repress;
            const bool released = (action.previousDown && !down) || tap || repress;
            m_Frame.Set(id, down, pressed, released, raw);
            action.previousDown = down;
        }
    }

    if (gamepad != nullptr && gamepad->IsConnected()) {
        for (std::size_t axis = 0; axis < m_PreviousAxes.size(); ++axis) {
            m_PreviousAxes[axis] = gamepad->GetAxis(static_cast<GamepadAxis>(axis));
        }
    } else {
        m_PreviousAxes.fill(0.0f);
    }
    return m_Frame;
}

void ActionMap::Reset() noexcept {
    m_Frame.Clear();
    for (Action &action : m_Actions) {
        action.previousDown = false;
    }
}

// ---------------------------------------------------------------------------
// ActionMap: rebinding
// ---------------------------------------------------------------------------

bool ActionMap::BeginRebind(ActionId id, std::size_t slot, float scale) {
    if (id >= m_Actions.size() || slot > m_Actions[id].bindings.size() || !std::isfinite(scale) ||
        scale == 0.0f || std::fabs(scale) > 1.0f) {
        return false;
    }
    m_RebindStatus = RebindStatus::Listening;
    m_RebindAction = id;
    m_RebindSlot = slot;
    m_RebindScale = scale;
    m_Captured = InputBinding();
    return true;
}

void ActionMap::CancelRebind() noexcept {
    if (m_RebindStatus == RebindStatus::Listening) {
        m_RebindStatus = RebindStatus::Cancelled;
    }
}

void ActionMap::AcknowledgeRebind() noexcept {
    if (m_RebindStatus == RebindStatus::Captured || m_RebindStatus == RebindStatus::Cancelled) {
        m_RebindStatus = RebindStatus::Idle;
        m_RebindAction = kInvalidAction;
    }
}

void ActionMap::CaptureRebind(const Keyboard *keyboard, const Mouse *mouse,
                              const Gamepad *gamepad) {
    bool found = false;
    InputBinding captured;
    if (keyboard != nullptr) {
        if (keyboard->IsKeyJustPressed(m_CancelKey)) {
            m_RebindStatus = RebindStatus::Cancelled;
            return;
        }
        std::size_t count = 0;
        const Key *keys = GetAllKeys(count);
        for (std::size_t i = 0; i < count && !found; ++i) {
            if (keyboard->IsKeyJustPressed(keys[i])) {
                captured = InputBinding::FromKey(keys[i], m_RebindScale);
                found = true;
            }
        }
    }
    if (!found && mouse != nullptr) {
        for (int button = 0; button < static_cast<int>(MouseButton::Count) && !found; ++button) {
            if (mouse->IsButtonJustPressed(static_cast<MouseButton>(button))) {
                captured = InputBinding::FromMouse(static_cast<MouseButton>(button), m_RebindScale);
                found = true;
            }
        }
    }
    if (!found && gamepad != nullptr && gamepad->IsConnected()) {
        for (int button = 0; button < static_cast<int>(GamepadButton::Count) && !found; ++button) {
            if (gamepad->IsButtonJustPressed(static_cast<GamepadButton>(button))) {
                captured = InputBinding::FromGamepadButton(static_cast<GamepadButton>(button),
                                                           m_RebindScale);
                found = true;
            }
        }
        for (int axis = 0; axis < static_cast<int>(GamepadAxis::Count) && !found; ++axis) {
            const float value = gamepad->GetAxis(static_cast<GamepadAxis>(axis));
            const float previous = m_PreviousAxes[static_cast<std::size_t>(axis)];
            if (std::isfinite(value) && std::fabs(value) >= kPressThreshold &&
                std::fabs(previous) < kPressThreshold) {
                const float direction = value < 0.0f ? -1.0f : 1.0f;
                captured = InputBinding::FromGamepadAxis(static_cast<GamepadAxis>(axis),
                                                         m_RebindScale * direction);
                found = true;
            }
        }
    }
    if (!found) {
        return;
    }

    Action &action = m_Actions[m_RebindAction];
    std::vector<InputBinding> bindings = action.bindings;
    if (m_RebindSlot < bindings.size()) {
        bindings[m_RebindSlot] = captured;
    } else {
        bindings.push_back(captured);
    }
    // The captured input appears once: drop any other slot already using it.
    std::vector<InputBinding> unique;
    unique.reserve(bindings.size());
    for (std::size_t i = 0; i < bindings.size(); ++i) {
        const bool isCapturedSlot = i == std::min(m_RebindSlot, bindings.size() - 1);
        if (!isCapturedSlot && bindings[i].SameInput(captured)) {
            continue;
        }
        unique.push_back(bindings[i]);
    }
    action.bindings = std::move(unique);
    m_Captured = captured;
    m_Suppressed.push_back({m_RebindAction, captured});
    m_RebindStatus = RebindStatus::Captured;
    Log::Info("[input] rebound ", action.name, " to ", captured.GetLabel());
}

// ---------------------------------------------------------------------------
// ActionMap: serialization
// ---------------------------------------------------------------------------

std::string ActionMap::SaveBindings() const {
    std::ostringstream out;
    out.imbue(std::locale::classic());
    out << "{\n  \"format\": \"GameEngine.InputBindings\",\n  \"version\": "
        << kBindingFormatVersion << ",\n  \"actions\": [";
    for (std::size_t i = 0; i < m_Actions.size(); ++i) {
        const Action &action = m_Actions[i];
        out << (i == 0 ? "\n" : ",\n") << "    {\n      \"name\": \"" << action.name
            << "\",\n      \"deadZone\": " << Number(action.deadZone) << ",\n      \"bindings\": [";
        for (std::size_t b = 0; b < action.bindings.size(); ++b) {
            const InputBinding &binding = action.bindings[b];
            out << (b == 0 ? "\n" : ",\n") << "        { \"device\": \""
                << DeviceName(binding.device) << "\", \"code\": \"" << CodeName(binding)
                << "\", \"scale\": " << Number(binding.scale) << " }";
        }
        out << (action.bindings.empty() ? "]" : "\n      ]") << "\n    }";
    }
    out << (m_Actions.empty() ? "]" : "\n  ]") << "\n}\n";
    return out.str();
}

bool ActionMap::LoadBindings(std::string_view json, std::string &error) {
    // ENG-P0-005 (F08): the whole file is validated (kinds, ranges, sizes)
    // into `pending` first; a malformed shape (e.g. "bindings": false) used to
    // read as an empty list and silently clear an action's bindings.
    error.clear();
    if (json.size() > kMaxBindingFileBytes) {
        error = "binding file exceeds " + std::to_string(kMaxBindingFileBytes) + " bytes";
        return false;
    }
    Assets::JsonAsset document;
    std::string parseError;
    Assets::JsonAsset::Limits limits;
    limits.maxDepth = 8;
    limits.maxNodes = 16384;
    limits.maxDecodedBytes = 4u * 1024u * 1024u;
    if (!document.Parse(json, parseError, limits)) {
        error = "binding file is not valid JSON: " + parseError;
        return false;
    }
    Assets::CheckedReader read(document, error);
    if (!read.Object("")) {
        error = "binding file is malformed: " + error;
        return false;
    }
    if (document.GetString("format") != "GameEngine.InputBindings") {
        error = "binding file has an unknown format";
        return false;
    }
    if (!document.Has("version")) {
        error = "binding file has no version";
        return false;
    }
    const double version = document.GetNumber("version", 0.0);
    if (document.GetKind("version") != Assets::JsonAsset::Kind::Number || !(version >= 1.0) ||
        std::floor(version) != version) {
        error = "binding file has an invalid version";
        return false;
    }
    if (version > static_cast<double>(kBindingFormatVersion)) {
        error = "binding file version " + Number(static_cast<float>(version)) +
                " is newer than supported version " + std::to_string(kBindingFormatVersion);
        return false;
    }

    struct Pending {
        ActionId id;
        float deadZone;
        std::vector<InputBinding> bindings;
    };
    std::vector<Pending> pending;
    std::size_t actionCount = 0;
    if (!read.OnlyKeys("", {"format", "version", "actions"}) ||
        !read.Array("actions", kMaxBindingFileActions, actionCount)) {
        error = "binding file actions are malformed: " + error;
        return false;
    }
    for (std::size_t i = 0; i < actionCount; ++i) {
        const std::string base = "actions." + std::to_string(i);
        std::string name;
        std::size_t bindingCount = 0;
        if (!read.OnlyKeys(base, {"name", "deadZone", "bindings"}) ||
            !read.String(base + ".name", 64, name) ||
            !read.Array(base + ".bindings", kMaxBindingsPerAction, bindingCount)) {
            error = "binding file is malformed: " + error;
            return false;
        }
        const ActionId id = Find(name);
        if (id == kInvalidAction) {
            Log::Warning("[input] binding file names unknown action '", name, "'; skipped");
            continue;
        }
        Pending entry{id, m_Actions[id].deadZone, {}};
        if (document.Has(base + ".deadZone")) {
            float deadZone = entry.deadZone;
            if (!read.Float(base + ".deadZone", deadZone) || !ValidDeadZone(deadZone)) {
                error = "action '" + name + "' has an invalid dead zone";
                return false;
            }
            entry.deadZone = deadZone;
        }
        for (std::size_t b = 0; b < bindingCount; ++b) {
            const std::string bindingBase = base + ".bindings." + std::to_string(b);
            const std::string label = "action '" + name + "' binding " + std::to_string(b);
            InputBinding binding;
            std::string device;
            std::string code;
            if (!read.OnlyKeys(bindingBase, {"device", "code", "scale"}) ||
                !read.String(bindingBase + ".device", 64, device) ||
                !read.String(bindingBase + ".code", 64, code) ||
                !read.OptionalFloat(bindingBase + ".scale", binding.scale)) {
                error = label + " is malformed: " + error;
                return false;
            }
            if (!ParseDevice(device, binding.device)) {
                error = label + " has an unknown device";
                return false;
            }
            if (!ParseCode(binding.device, code, binding.code)) {
                error = label + " has an unknown code";
                return false;
            }
            if (!binding.IsValid()) {
                error = label + " is invalid";
                return false;
            }
            for (const InputBinding &existing : entry.bindings) {
                if (existing.SameInput(binding)) {
                    error = "action '" + name + "' binds the same input twice";
                    return false;
                }
            }
            entry.bindings.push_back(binding);
        }
        for (const Pending &other : pending) {
            if (other.id == id) {
                error = "binding file lists action '" + name + "' twice";
                return false;
            }
        }
        pending.push_back(std::move(entry));
    }

    for (Pending &entry : pending) {
        m_Actions[entry.id].deadZone = entry.deadZone;
        m_Actions[entry.id].bindings = std::move(entry.bindings);
    }
    m_Suppressed.clear();
    return true;
}

} // namespace Engine
