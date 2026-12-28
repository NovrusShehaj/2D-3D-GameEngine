// Platform-independent input snapshots and fixed-tick edge handoff.
#pragma once

#include <array>
#include <cstddef>
#include <cstdint>

namespace Engine {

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

} // namespace Engine
