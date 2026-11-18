#include "Engine/Render3D/LightClusters.hpp"
#include "Engine/Render3D/Renderer3D.hpp"
#include <algorithm>
#include <cmath>
#include <stdexcept>
namespace Engine::Render3D {
namespace {
struct Basis {
    Vec3 position, forward, right, up;
    float tanY = 1, tanX = 1;
};
Basis CameraBasis(const Camera3D &c) {
    Basis b;
    b.position = c.position;
    b.forward = Normalize(c.target - c.position);
    b.right = Normalize(Cross(b.forward, c.up));
    b.up = Cross(b.right, b.forward);
    b.tanY = std::tan(c.verticalFov / 2);
    b.tanX = b.tanY * c.aspect;
    return b;
}
// View-space coordinates with depth along the forward axis (positive in front).
Vec3 ToView(const Basis &b, Vec3 world) {
    const Vec3 d = world - b.position;
    return {Dot(d, b.right), Dot(d, b.up), Dot(d, b.forward)};
}
float SliceDepth(const LightClusters &c, int slice) {
    const float t = static_cast<float>(slice) / static_cast<float>(c.config.slices);
    return c.nearPlane * std::pow(c.farPlane / c.nearPlane, t);
}
} // namespace
int LightClusters::ClusterOf(const Camera3D &camera, Vec3 world) const {
    const auto b = CameraBasis(camera);
    const auto v = ToView(b, world);
    if (v.z < nearPlane || v.z > farPlane)
        return -1;
    const float nx = v.x / (v.z * b.tanX), ny = v.y / (v.z * b.tanY);
    if (std::abs(nx) > 1 || std::abs(ny) > 1)
        return -1;
    const int tx =
        std::min(config.tilesX - 1, static_cast<int>((nx * .5f + .5f) * float(config.tilesX)));
    const int ty =
        std::min(config.tilesY - 1, static_cast<int>((ny * .5f + .5f) * float(config.tilesY)));
    const int s = std::clamp(
        static_cast<int>(std::floor(std::log(v.z / nearPlane) / std::log(farPlane / nearPlane) *
                                    float(config.slices))),
        0, config.slices - 1);
    return (s * config.tilesY + ty) * config.tilesX + tx;
}
LightClusters BuildLightClusters(const Camera3D &camera, const Lighting &lighting,
                                 ClusterConfig config) {
    if (config.tilesX < 1 || config.tilesX > 64 || config.tilesY < 1 || config.tilesY > 64 ||
        config.slices < 1 || config.slices > 64 || config.maxLightsPerCluster < 1 ||
        config.maxLightsPerCluster > 255)
        throw std::invalid_argument("invalid light cluster configuration");
    if (lighting.points.size() > 1024 || lighting.spots.size() > 256)
        throw std::invalid_argument("clustered light limits (1024 point, 256 spot)");
    if (!(camera.nearPlane > 0) || !(camera.farPlane > camera.nearPlane) ||
        !std::isfinite(camera.farPlane) || !(camera.aspect > 0) || !(camera.verticalFov > 0))
        throw std::invalid_argument("invalid cluster camera");
    LightClusters c;
    c.config = config;
    c.nearPlane = camera.nearPlane;
    c.farPlane = camera.farPlane;
    for (const auto &l : lighting.points) {
        if (!IsFinite(l.position) || !IsFinite(l.color) || !std::isfinite(l.intensity) ||
            l.intensity < 0 || !std::isfinite(l.range) || l.range <= 0)
            throw std::invalid_argument("invalid point light");
        PackedLight p;
        p.position = l.position;
        p.range = l.range;
        p.color = l.color * l.intensity;
        c.lights.push_back(p);
    }
    int shadowed = 0;
    for (const auto &l : lighting.spots) {
        if (!IsFinite(l.position) || !IsFinite(l.color) || !std::isfinite(l.intensity) ||
            l.intensity < 0 || !std::isfinite(l.range) || l.range <= .05f ||
            !std::isfinite(l.innerAngle) || !std::isfinite(l.outerAngle) || l.innerAngle < 0 ||
            l.outerAngle <= l.innerAngle || l.outerAngle >= 1.55f)
            throw std::invalid_argument("invalid spotlight");
        PackedLight p;
        p.position = l.position;
        p.range = l.range;
        p.color = l.color * l.intensity;
        p.spot = 1;
        p.direction = Normalize(l.direction);
        p.cosInner = std::cos(l.innerAngle);
        p.cosOuter = std::cos(l.outerAngle);
        p.shadowLayer = l.shadow && shadowed < 4 ? shadowed++ : -1;
        c.lights.push_back(p);
    }
    const auto b = CameraBasis(camera);
    const auto clusters = c.ClusterCount();
    std::vector<std::vector<std::uint32_t>> lists(clusters);
    std::vector<float> sliceDepth(static_cast<std::size_t>(config.slices) + 1);
    for (int s = 0; s <= config.slices; ++s)
        sliceDepth[static_cast<std::size_t>(s)] = SliceDepth(c, s);
    for (std::uint32_t index = 0; index < c.lights.size(); ++index) {
        const auto &light = c.lights[index];
        const auto v = ToView(b, light.position);
        const float r = light.range;
        if (v.z + r < c.nearPlane || v.z - r > c.farPlane)
            continue;
        // Depth slices touched by the sphere.
        const auto sliceOf = [&](float depth) {
            if (depth <= c.nearPlane)
                return 0;
            return std::clamp(static_cast<int>(std::floor(std::log(depth / c.nearPlane) /
                                                          std::log(c.farPlane / c.nearPlane) *
                                                          float(config.slices))),
                              0, config.slices - 1);
        };
        const int s0 = sliceOf(v.z - r), s1 = sliceOf(v.z + r);
        // Screen tiles: bounds of the sphere's view-space box projected at its
        // nearest depth; crossing the near plane covers the whole screen.
        int x0 = 0, x1 = config.tilesX - 1, y0 = 0, y1 = config.tilesY - 1;
        if (v.z - r > c.nearPlane) {
            const float zn = v.z - r;
            const auto tile = [](float ndc, int tiles) {
                return std::clamp(static_cast<int>(std::floor((ndc * .5f + .5f) * float(tiles))), 0,
                                  tiles - 1);
            };
            const float minX = std::min((v.x - r) / zn, (v.x - r) / (v.z + r)) / b.tanX,
                        maxX = std::max((v.x + r) / zn, (v.x + r) / (v.z + r)) / b.tanX,
                        minY = std::min((v.y - r) / zn, (v.y - r) / (v.z + r)) / b.tanY,
                        maxY = std::max((v.y + r) / zn, (v.y + r) / (v.z + r)) / b.tanY;
            if (maxX < -1 || minX > 1 || maxY < -1 || minY > 1)
                continue;
            x0 = tile(minX, config.tilesX);
            x1 = tile(maxX, config.tilesX);
            y0 = tile(minY, config.tilesY);
            y1 = tile(maxY, config.tilesY);
        }
        for (int s = s0; s <= s1; ++s) {
            const float dn = sliceDepth[static_cast<std::size_t>(s)],
                        df = sliceDepth[static_cast<std::size_t>(s) + 1];
            for (int y = y0; y <= y1; ++y)
                for (int x = x0; x <= x1; ++x) {
                    // Exact sphere vs cluster view-space AABB rejection.
                    const float ax = (2 * float(x) / float(config.tilesX) - 1) * b.tanX,
                                bx = (2 * float(x + 1) / float(config.tilesX) - 1) * b.tanX,
                                ay = (2 * float(y) / float(config.tilesY) - 1) * b.tanY,
                                by = (2 * float(y + 1) / float(config.tilesY) - 1) * b.tanY;
                    const float lx = std::min(ax * dn, ax * df), hx = std::max(bx * dn, bx * df),
                                ly = std::min(ay * dn, ay * df), hy = std::max(by * dn, by * df);
                    const float cx = std::clamp(v.x, lx, hx), cy = std::clamp(v.y, ly, hy),
                                cz = std::clamp(v.z, dn, df);
                    const float dx = v.x - cx, dy = v.y - cy, dz = v.z - cz;
                    if (dx * dx + dy * dy + dz * dz > r * r)
                        continue;
                    auto &list = lists[static_cast<std::size_t>(
                        (s * config.tilesY + y) * config.tilesX + x)];
                    if (list.size() < static_cast<std::size_t>(config.maxLightsPerCluster))
                        list.push_back(index);
                    else
                        ++c.overflow;
                }
        }
    }
    c.offsets.resize(clusters);
    c.counts.resize(clusters);
    for (std::size_t i = 0; i < clusters; ++i) {
        c.offsets[i] = static_cast<std::uint32_t>(c.indices.size());
        c.counts[i] = static_cast<std::uint32_t>(lists[i].size());
        c.maxPerCluster = std::max(c.maxPerCluster, c.counts[i]);
        c.indices.insert(c.indices.end(), lists[i].begin(), lists[i].end());
    }
    c.references = c.indices.size();
    if (c.indices.size() >= (1u << 24))
        throw std::length_error("light cluster index capacity");
    return c;
}
} // namespace Engine::Render3D
