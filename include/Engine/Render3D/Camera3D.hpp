#pragma once
#include "Engine/Math/Math3D.hpp"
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
} // namespace Engine::Render3D
