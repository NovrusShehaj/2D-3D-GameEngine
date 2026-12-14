// ActionMap.hpp
//
// P12: named input actions over keyboard, mouse, and gamepad devices, with
// dead zones, runtime rebinding, and a versioned JSON binding file.
//
// Model:
//  * An action is declared by code (AddAction) as a Button or an Axis and is
//    referred to by its ActionId (dense index, at most ActionFrame::kMaxActions).
//  * A binding names one device input. `scale` is the binding's contribution:
//    for Axis actions a key/button contributes `scale` while held and a gamepad
//    axis contributes `value * scale`; for Button actions bound to a gamepad
//    axis, the sign of `scale` selects the half of the axis (+ or -).
//  * Dead zones apply to gamepad axes per action: |v| < deadZone reads 0, the
//    remainder is rescaled to [0, 1] so the response is continuous.
//  * Update() evaluates every action once per frame, after InputSystem::Update.
//    A Button is down when any binding is held or an axis half reaches the
//    press threshold (0.5). Axis values are clamped to [-1, 1]; an Axis is down
//    when |value| >= 0.5. Values are quantized to 1/127 so that recordings and
//    live evaluation produce bit-identical frames.
//  * Edges: pressed when an action goes up -> down; released when down -> up.
//    A key/mouse tap that is pressed and released inside one polled frame, while
//    the action was up, reports both pressed and released with down == false.
//    A held binding released and pressed again inside one frame reports both
//    edges with down == true (a re-press, e.g. an immediate second jump).
//    Pressing a second binding while the action is already down is not an edge.
//
// Fixed-step use: frames are produced once per rendered frame; ActionLatch
// hands their edges to fixed ticks exactly once (see below).
//
// Rebinding: BeginRebind() listens for the next newly pressed key, mouse
// button, gamepad button, or gamepad axis crossing 0.5. While listening every
// action reads up. The cancel key (Escape by default) cancels. The captured
// input stays suppressed for its action until it is released, so the press that
// rebinds an action never triggers it.
//
// Serialization: SaveBindings()/LoadBindings() persist bindings and dead zones
// (not the action set). LoadBindings is transactional: any invalid entry, an
// unknown format, or a newer version leaves the map unchanged and reports why.
// Unknown action names are skipped with a warning so old files keep loading.
// ENG-P0-005: the file is bounded (64 KiB, 4 x kMaxActions actions, 16
// bindings per action) and every value is kind-checked; a wrong shape such as
// "bindings": false or a non-numeric scale is an error, never "no bindings".
//
// Main-thread only. Update() allocates only when a rebind capture completes.
#pragma once

#include "InputCodes.hpp"

#include <array>
#include <cstddef>
#include <cstdint>
#include <string>
#include <string_view>
#include <vector>

namespace Engine {

class Gamepad;
class InputSystem;
class Keyboard;
class Mouse;

enum class BindingDevice : std::uint8_t { Key, MouseButton, GamepadButton, GamepadAxis };

struct InputBinding {
    BindingDevice device = BindingDevice::Key;
    int code = -1;
    float scale = 1.0f;

    static InputBinding FromKey(Key key, float scale = 1.0f) noexcept;
    static InputBinding FromMouse(MouseButton button, float scale = 1.0f) noexcept;
    static InputBinding FromGamepadButton(GamepadButton button, float scale = 1.0f) noexcept;
    static InputBinding FromGamepadAxis(GamepadAxis axis, float scale = 1.0f) noexcept;

    // Valid device code and a finite, nonzero scale with |scale| <= 1.
    bool IsValid() const noexcept;
    // Human-readable label for prompts, e.g. "Space", "Pad A", "Pad LeftX-".
    std::string GetLabel() const;

    // Same device input, and for gamepad axes the same half (scale sign).
    bool SameInput(const InputBinding &other) const noexcept;
    friend bool operator==(const InputBinding &a, const InputBinding &b) noexcept {
        return a.device == b.device && a.code == b.code && a.scale == b.scale;
    }
    friend bool operator!=(const InputBinding &a, const InputBinding &b) noexcept {
        return !(a == b);
    }
};

enum class ActionType : std::uint8_t { Button, Axis };

using ActionId = std::uint32_t;
inline constexpr ActionId kInvalidAction = 0xFFFFFFFFu;

// Fixed-size snapshot of every action for one frame or one fixed tick.
class ActionFrame {
  public:
    static constexpr std::size_t kMaxActions = 32;

    bool IsDown(ActionId id) const noexcept { return Bit(m_Down, id); }
    bool WasPressed(ActionId id) const noexcept { return Bit(m_Pressed, id); }
    bool WasReleased(ActionId id) const noexcept { return Bit(m_Released, id); }
    float GetValue(ActionId id) const noexcept;
    std::int8_t GetRawValue(ActionId id) const noexcept;

    void Set(ActionId id, bool down, bool pressed, bool released, std::int8_t rawValue) noexcept;
    void SetBits(std::uint32_t down, std::uint32_t pressed, std::uint32_t released) noexcept {
        m_Down = down;
        m_Pressed = pressed;
        m_Released = released;
    }
    void SetRawValue(ActionId id, std::int8_t rawValue) noexcept;
    void Clear() noexcept { *this = ActionFrame(); }

    std::uint32_t GetDownBits() const noexcept { return m_Down; }
    std::uint32_t GetPressedBits() const noexcept { return m_Pressed; }
    std::uint32_t GetReleasedBits() const noexcept { return m_Released; }

    friend bool operator==(const ActionFrame &a, const ActionFrame &b) noexcept {
        return a.m_Down == b.m_Down && a.m_Pressed == b.m_Pressed && a.m_Released == b.m_Released &&
               a.m_Values == b.m_Values;
    }
    friend bool operator!=(const ActionFrame &a, const ActionFrame &b) noexcept {
        return !(a == b);
    }

    static std::int8_t Quantize(float value) noexcept;

  private:
    static bool Bit(std::uint32_t bits, ActionId id) noexcept {
        return id < kMaxActions && ((bits >> id) & 1u) != 0u;
    }

    std::uint32_t m_Down = 0;
    std::uint32_t m_Pressed = 0;
    std::uint32_t m_Released = 0;
    std::array<std::int8_t, kMaxActions> m_Values{};
};

// Hands per-frame edges to fixed ticks exactly once. Push() once per rendered
// frame; Consume() once per fixed tick. A tick sees the latest held state and
// values plus every edge pushed since the previous Consume(); a second tick in
// the same frame sees held state only, and a frame with no tick carries its
// edges to the next tick.
class ActionLatch {
  public:
    void Push(const ActionFrame &frame) noexcept;
    ActionFrame Consume() noexcept;
    void Reset() noexcept;

  private:
    ActionFrame m_Latest;
    std::uint32_t m_PendingPressed = 0;
    std::uint32_t m_PendingReleased = 0;
};

class ActionMap {
  public:
    static constexpr float kPressThreshold = 0.5f;
    static constexpr std::uint32_t kBindingFormatVersion = 1;
    static constexpr std::size_t kMaxBindingFileBytes = 64u * 1024u;
    static constexpr std::size_t kMaxBindingFileActions = 4u * ActionFrame::kMaxActions;
    static constexpr std::size_t kMaxBindingsPerAction = 16;

    enum class RebindStatus { Idle, Listening, Captured, Cancelled };

    // Names are 1-32 characters of [A-Za-z0-9_.-] and unique. Throws
    // std::invalid_argument on a bad name/dead zone or when the map is full.
    ActionId AddAction(std::string name, ActionType type, float deadZone = 0.2f);
    ActionId Find(std::string_view name) const noexcept;
    std::size_t GetActionCount() const noexcept { return m_Actions.size(); }
    // Throws std::out_of_range for an invalid id.
    const std::string &GetName(ActionId id) const;
    ActionType GetType(ActionId id) const;

    // Rejects invalid bindings and duplicates of the same input.
    bool AddBinding(ActionId id, InputBinding binding);
    bool SetBindings(ActionId id, std::vector<InputBinding> bindings);
    bool ClearBindings(ActionId id);
    const std::vector<InputBinding> &GetBindings(ActionId id) const;

    // Dead zone in [0, 0.95].
    bool SetDeadZone(ActionId id, float deadZone);
    float GetDeadZone(ActionId id) const;

    // -1 (default) reads the lowest connected gamepad; otherwise a joystick id.
    void SetGamepad(int id) noexcept { m_GamepadId = id; }
    int GetGamepad() const noexcept { return m_GamepadId; }

    // Evaluates every action. Null devices read as released.
    const ActionFrame &Update(const Keyboard *keyboard, const Mouse *mouse, const Gamepad *gamepad);
    const ActionFrame &Update(InputSystem &input);
    const ActionFrame &GetFrame() const noexcept { return m_Frame; }
    // Forgets previous state (no edges are produced for inputs already held).
    void Reset() noexcept;

    // Rebinding capture. `slot` replaces that binding, or appends when slot ==
    // GetBindings(id).size(). `scale` is the requested contribution; a captured
    // gamepad axis multiplies it by the direction the axis was pushed.
    bool BeginRebind(ActionId id, std::size_t slot, float scale = 1.0f);
    void CancelRebind() noexcept;
    RebindStatus GetRebindStatus() const noexcept { return m_RebindStatus; }
    ActionId GetRebindAction() const noexcept { return m_RebindAction; }
    const InputBinding &GetLastCapturedBinding() const noexcept { return m_Captured; }
    // Returns Captured/Cancelled to Idle once the caller has observed it.
    void AcknowledgeRebind() noexcept;
    void SetRebindCancelKey(Key key) noexcept { m_CancelKey = key; }

    std::string SaveBindings() const;
    bool LoadBindings(std::string_view json, std::string &error);

  private:
    struct Action {
        std::string name;
        ActionType type = ActionType::Button;
        float deadZone = 0.2f;
        std::vector<InputBinding> bindings;
        bool previousDown = false;
    };

    struct DeviceSample {
        float value = 0.0f; // Key/button: 0 or 1. Axis: dead-zoned, signed.
        bool down = false;
        bool justPressed = false;
        bool justReleased = false;
    };

    const Action &Get(ActionId id) const;
    Action &Get(ActionId id);
    DeviceSample Sample(const InputBinding &binding, float deadZone, const Keyboard *keyboard,
                        const Mouse *mouse, const Gamepad *gamepad) const noexcept;
    void CaptureRebind(const Keyboard *keyboard, const Mouse *mouse, const Gamepad *gamepad);
    bool IsSuppressed(ActionId id, const InputBinding &binding) const noexcept;
    void ReleaseSuppressions(const Keyboard *keyboard, const Mouse *mouse,
                             const Gamepad *gamepad) noexcept;

    std::vector<Action> m_Actions;
    ActionFrame m_Frame;
    int m_GamepadId = -1;

    RebindStatus m_RebindStatus = RebindStatus::Idle;
    ActionId m_RebindAction = kInvalidAction;
    std::size_t m_RebindSlot = 0;
    float m_RebindScale = 1.0f;
    InputBinding m_Captured;
    Key m_CancelKey = Key::Escape;
    std::array<float, static_cast<std::size_t>(GamepadAxis::Count)> m_PreviousAxes{};

    struct Suppression {
        ActionId action = kInvalidAction;
        InputBinding binding;
    };
    std::vector<Suppression> m_Suppressed;
};

} // namespace Engine
