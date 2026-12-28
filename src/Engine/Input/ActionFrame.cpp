#include "Engine/Input/ActionFrame.hpp"

#include <algorithm>
#include <cmath>

namespace Engine {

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
    const std::uint32_t mask = 1u << id;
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

} // namespace Engine
