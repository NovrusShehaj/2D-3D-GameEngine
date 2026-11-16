// Mat4.hpp
//
// P08: column-major 4x4 matrix used by the 2D camera and sprite shader.
#pragma once

namespace Engine {

struct Mat4 {
    float m[16] = {1.0f, 0.0f, 0.0f, 0.0f, 0.0f, 1.0f, 0.0f, 0.0f,
                   0.0f, 0.0f, 1.0f, 0.0f, 0.0f, 0.0f, 0.0f, 1.0f};

    static Mat4 Identity() noexcept { return {}; }

    static Mat4 Orthographic(float left, float right, float bottom, float top,
                             float nearPlane = -1.0f, float farPlane = 1.0f) noexcept {
        Mat4 result;
        result.m[0] = 2.0f / (right - left);
        result.m[5] = 2.0f / (top - bottom);
        result.m[10] = -2.0f / (farPlane - nearPlane);
        result.m[12] = -(right + left) / (right - left);
        result.m[13] = -(top + bottom) / (top - bottom);
        result.m[14] = -(farPlane + nearPlane) / (farPlane - nearPlane);
        result.m[15] = 1.0f;
        return result;
    }

    const float *Data() const noexcept { return m; }
};

} // namespace Engine
