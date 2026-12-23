#pragma once
#include "Mat4.hpp"
#include "Vec3.hpp"
#include <algorithm>
#include <array>
#include <limits>
namespace Engine {
inline Mat4 operator*(const Mat4 &a, const Mat4 &b) {
    Mat4 r;
    for (int c = 0; c < 4; ++c)
        for (int row = 0; row < 4; ++row) {
            r.m[c * 4 + row] = 0;
            for (int k = 0; k < 4; ++k)
                r.m[c * 4 + row] += a.m[k * 4 + row] * b.m[c * 4 + k];
        }
    return r;
}
inline Vec3 TransformPoint(const Mat4 &m, Vec3 p) {
    const float w = m.m[3] * p.x + m.m[7] * p.y + m.m[11] * p.z + m.m[15];
    if (std::abs(w) < 1e-8f)
        throw std::invalid_argument("point at infinity");
    return {(m.m[0] * p.x + m.m[4] * p.y + m.m[8] * p.z + m.m[12]) / w,
            (m.m[1] * p.x + m.m[5] * p.y + m.m[9] * p.z + m.m[13]) / w,
            (m.m[2] * p.x + m.m[6] * p.y + m.m[10] * p.z + m.m[14]) / w};
}
inline Mat4 Inverse(const Mat4 &m) {
    double a[4][8]{};
    for (int r = 0; r < 4; ++r) {
        for (int c = 0; c < 4; ++c)
            a[r][c] = m.m[c * 4 + r];
        a[r][r + 4] = 1;
    }
    for (int c = 0; c < 4; ++c) {
        int pivot = c;
        for (int r = c + 1; r < 4; ++r)
            if (std::abs(a[r][c]) > std::abs(a[pivot][c]))
                pivot = r;
        if (std::abs(a[pivot][c]) < 1e-12)
            throw std::invalid_argument("singular transform");
        for (int k = 0; k < 8; ++k)
            std::swap(a[pivot][k], a[c][k]);
        const double d = a[c][c];
        for (int k = 0; k < 8; ++k)
            a[c][k] /= d;
        for (int r = 0; r < 4; ++r)
            if (r != c) {
                const double f = a[r][c];
                for (int k = 0; k < 8; ++k)
                    a[r][k] -= f * a[c][k];
            }
    }
    Mat4 out;
    for (int r = 0; r < 4; ++r)
        for (int c = 0; c < 4; ++c)
            out.m[c * 4 + r] = static_cast<float>(a[r][c + 4]);
    return out;
}
// Hamilton product; unit quaternions compose rotations (a after b).
inline Quaternion operator*(Quaternion a, Quaternion b) {
    return {a.w * b.x + a.x * b.w + a.y * b.z - a.z * b.y,
            a.w * b.y - a.x * b.z + a.y * b.w + a.z * b.x,
            a.w * b.z + a.x * b.y - a.y * b.x + a.z * b.w,
            a.w * b.w - a.x * b.x - a.y * b.y - a.z * b.z};
}
inline Quaternion Conjugate(Quaternion q) { return {-q.x, -q.y, -q.z, q.w}; }
inline Quaternion AxisAngle(Vec3 axis, float radians) {
    const auto a = Normalize(axis);
    const float s = std::sin(radians / 2);
    return {a.x * s, a.y * s, a.z * s, std::cos(radians / 2)};
}
inline Vec3 Rotate(Quaternion q, Vec3 v) {
    const Vec3 u{q.x, q.y, q.z};
    const Vec3 t = Cross(u, v) * 2.0f;
    return v + t * q.w + Cross(u, t);
}
// Shortest-arc rotation taking unit direction from onto unit direction to.
inline Quaternion FromTo(Vec3 from, Vec3 to) {
    const auto a = Normalize(from), b = Normalize(to);
    const float d = Dot(a, b);
    if (d < -0.999999f) {
        auto axis = Cross(Vec3{1, 0, 0}, a);
        if (Length(axis) < 1e-4f)
            axis = Cross(Vec3{0, 1, 0}, a);
        return AxisAngle(axis, 3.14159265f);
    }
    const auto c = Cross(a, b);
    Quaternion q{c.x, c.y, c.z, 1 + d};
    const float l = std::sqrt(q.x * q.x + q.y * q.y + q.z * q.z + q.w * q.w);
    return {q.x / l, q.y / l, q.z / l, q.w / l};
}
inline Mat4 TRS(Vec3 p, Quaternion q = {}, Vec3 s = {1, 1, 1}) {
    if (!IsFinite(p) || !IsFinite(s) || s.x == 0 || s.y == 0 || s.z == 0)
        throw std::invalid_argument("invalid TRS");
    const float l = std::sqrt(q.x * q.x + q.y * q.y + q.z * q.z + q.w * q.w);
    if (!std::isfinite(l) || l < 1e-8f)
        throw std::invalid_argument("invalid quaternion");
    q.x /= l;
    q.y /= l;
    q.z /= l;
    q.w /= l;
    Mat4 m;
    m.m[0] = (1 - 2 * (q.y * q.y + q.z * q.z)) * s.x;
    m.m[1] = 2 * (q.x * q.y + q.z * q.w) * s.x;
    m.m[2] = 2 * (q.x * q.z - q.y * q.w) * s.x;
    m.m[4] = 2 * (q.x * q.y - q.z * q.w) * s.y;
    m.m[5] = (1 - 2 * (q.x * q.x + q.z * q.z)) * s.y;
    m.m[6] = 2 * (q.y * q.z + q.x * q.w) * s.y;
    m.m[8] = 2 * (q.x * q.z + q.y * q.w) * s.z;
    m.m[9] = 2 * (q.y * q.z - q.x * q.w) * s.z;
    m.m[10] = (1 - 2 * (q.x * q.x + q.y * q.y)) * s.z;
    m.m[12] = p.x;
    m.m[13] = p.y;
    m.m[14] = p.z;
    return m;
}
inline Mat4 LookAt(Vec3 eye, Vec3 target, Vec3 up = {0, 1, 0}) {
    const Vec3 f = Normalize(target - eye), r = Normalize(Cross(f, up)), u = Cross(r, f);
    Mat4 m;
    m.m[0] = r.x;
    m.m[4] = r.y;
    m.m[8] = r.z;
    m.m[1] = u.x;
    m.m[5] = u.y;
    m.m[9] = u.z;
    m.m[2] = -f.x;
    m.m[6] = -f.y;
    m.m[10] = -f.z;
    m.m[12] = -Dot(r, eye);
    m.m[13] = -Dot(u, eye);
    m.m[14] = Dot(f, eye);
    return m;
}
inline Mat4 Perspective(float fov, float aspect, float nearPlane, float farPlane) {
    if (!std::isfinite(fov) || !std::isfinite(aspect) || !std::isfinite(nearPlane) ||
        !std::isfinite(farPlane) || fov <= 0 || fov >= 3.13f || aspect <= 0 || nearPlane <= 0 ||
        farPlane <= nearPlane)
        throw std::invalid_argument("invalid perspective");
    const float t = 1 / std::tan(fov / 2);
    Mat4 m{};
    for (float &v : m.m)
        v = 0;
    m.m[0] = t / aspect;
    m.m[5] = t;
    m.m[10] = (farPlane + nearPlane) / (nearPlane - farPlane);
    m.m[11] = -1;
    m.m[14] = 2 * farPlane * nearPlane / (nearPlane - farPlane);
    return m;
}
struct Bounds3D {
    Vec3 min{std::numeric_limits<float>::max(), std::numeric_limits<float>::max(),
             std::numeric_limits<float>::max()};
    Vec3 max{-std::numeric_limits<float>::max(), -std::numeric_limits<float>::max(),
             -std::numeric_limits<float>::max()};
    void Include(Vec3 p) {
        min = {std::min(min.x, p.x), std::min(min.y, p.y), std::min(min.z, p.z)};
        max = {std::max(max.x, p.x), std::max(max.y, p.y), std::max(max.z, p.z)};
    }
    bool IsValid() const {
        return IsFinite(min) && IsFinite(max) && min.x <= max.x && min.y <= max.y && min.z <= max.z;
    }
    std::array<Vec3, 8> Corners() const {
        return {{{min.x, min.y, min.z},
                 {max.x, min.y, min.z},
                 {min.x, max.y, min.z},
                 {max.x, max.y, min.z},
                 {min.x, min.y, max.z},
                 {max.x, min.y, max.z},
                 {min.x, max.y, max.z},
                 {max.x, max.y, max.z}}};
    }
    Bounds3D Transformed(const Mat4 &m) const {
        Bounds3D out;
        for (auto p : Corners())
            out.Include(TransformPoint(m, p));
        return out;
    }
};
struct Frustum {
    struct Plane {
        Vec3 normal;
        float distance = 0;
    };
    std::array<Plane, 6> planes;
    explicit Frustum(const Mat4 &m) {
        for (int i = 0; i < 6; ++i) {
            const int row = i / 2;
            const float sign = i % 2 == 0 ? 1.0f : -1.0f;
            auto &p = planes[static_cast<std::size_t>(i)];
            p.normal = {m.m[3] + sign * m.m[row], m.m[7] + sign * m.m[4 + row],
                        m.m[11] + sign * m.m[8 + row]};
            p.distance = m.m[15] + sign * m.m[12 + row];
            const float l = Length(p.normal);
            if (l < 1e-8f)
                throw std::invalid_argument("invalid frustum");
            p.normal = p.normal / l;
            p.distance /= l;
        }
    }
    bool Intersects(Bounds3D b) const {
        if (!b.IsValid())
            return false;
        for (auto p : planes) {
            Vec3 v{p.normal.x >= 0 ? b.max.x : b.min.x, p.normal.y >= 0 ? b.max.y : b.min.y,
                   p.normal.z >= 0 ? b.max.z : b.min.z};
            if (Dot(p.normal, v) + p.distance < 0)
                return false;
        }
        return true;
    }
    bool IntersectsSphere(Vec3 center, float radius) const {
        if (!IsFinite(center) || !std::isfinite(radius) || radius < 0)
            return false;
        for (auto p : planes)
            if (Dot(p.normal, center) + p.distance < -radius)
                return false;
        return true;
    }
};
} // namespace Engine
