// Vec2.hpp
//
// Small engine-owned 2D vector used by the public input API. Keeping this
// type in the engine avoids leaking third-party math types into public headers.
#pragma once

namespace Engine {

struct Vec2 {
    float x = 0.0f;
    float y = 0.0f;

    constexpr Vec2() noexcept = default;
    constexpr Vec2(float xValue, float yValue) noexcept : x(xValue), y(yValue) {}

    constexpr Vec2 operator+(Vec2 other) const noexcept { return {x + other.x, y + other.y}; }
    constexpr Vec2 operator-(Vec2 other) const noexcept { return {x - other.x, y - other.y}; }
    constexpr Vec2 operator*(float scalar) const noexcept { return {x * scalar, y * scalar}; }
    constexpr Vec2 operator/(float scalar) const noexcept { return {x / scalar, y / scalar}; }
    constexpr Vec2 &operator+=(Vec2 other) noexcept {
        x += other.x;
        y += other.y;
        return *this;
    }
    constexpr Vec2 &operator-=(Vec2 other) noexcept {
        x -= other.x;
        y -= other.y;
        return *this;
    }
};

} // namespace Engine
