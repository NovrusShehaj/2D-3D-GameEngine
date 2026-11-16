// Rect.hpp
//
// P08: axis-aligned rectangle in world/screen coordinates (top-left origin).
#pragma once

namespace Engine {

struct Rect {
    float x = 0.0f;
    float y = 0.0f;
    float width = 0.0f;
    float height = 0.0f;

    constexpr Rect() noexcept = default;
    constexpr Rect(float xValue, float yValue, float widthValue, float heightValue) noexcept
        : x(xValue), y(yValue), width(widthValue), height(heightValue) {}

    constexpr float Right() const noexcept { return x + width; }
    constexpr float Bottom() const noexcept { return y + height; }
    constexpr bool Contains(float px, float py) const noexcept {
        return px >= x && px < Right() && py >= y && py < Bottom();
    }
};

} // namespace Engine
