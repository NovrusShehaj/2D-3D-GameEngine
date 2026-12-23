#pragma once
#include "Engine/Math/Math3D.hpp"
#include <cmath>
#include <stdexcept>
namespace Engine::Render3D {
struct Camera3D {
    Vec3 position{0, 0, 3}, target{}, up{0, 1, 0};
    float verticalFov = 1.04719755f, aspect = 1, nearPlane = 0.1f, farPlane = 100;
    Mat4 View() const { return LookAt(position, target, up); }
    Mat4 Projection() const { return Perspective(verticalFov, aspect, nearPlane, farPlane); }
    Mat4 ViewProjection() const { return Projection() * View(); }
    std::array<Vec3, 8> SliceCorners(float nearDistance, float farDistance) const {
        const Vec3 f = Normalize(target - position), r = Normalize(Cross(f, up)), u = Cross(r, f);
        std::array<Vec3, 8> result{};
        std::size_t index = 0;
        for (float distance : {nearDistance, farDistance}) {
            const float h = std::tan(verticalFov / 2) * distance, w = h * aspect;
            for (float y : {-1.0f, 1.0f})
                for (float x : {-1.0f, 1.0f})
                    result[index++] = position + f * distance + r * (w * x) + u * (h * y);
        }
        return result;
    }
};
// Rejects cameras whose projection would be non-finite or degenerate: finite
// position/target/up with a forward direction not parallel to up, field of view
// in (0, pi), finite positive aspect, 0 < near < far with far/near <= 1e7.
inline void ValidateCamera(const Camera3D &c) {
    const auto forward = c.target - c.position;
    const float ratio = c.farPlane / c.nearPlane;
    if (!IsFinite(c.position) || !IsFinite(c.target) || !IsFinite(c.up) ||
        !(Length(forward) > 1e-6f) || !std::isfinite(c.verticalFov) || !(c.verticalFov > 1e-4f) ||
        !(c.verticalFov < 3.1414f) || !std::isfinite(c.aspect) || !(c.aspect > 1e-4f) ||
        !(c.aspect < 1e4f) || !std::isfinite(c.nearPlane) || !(c.nearPlane > 0) ||
        !std::isfinite(c.farPlane) || !(c.farPlane > c.nearPlane) || !std::isfinite(ratio) ||
        ratio > 1e7f)
        throw std::invalid_argument("invalid camera");
    const auto side = Cross(forward / Length(forward), c.up);
    if (!(Length(side) > 1e-6f * std::max(1.0f, Length(c.up))))
        throw std::invalid_argument("invalid camera: up is parallel to the view direction");
}
} // namespace Engine::Render3D
