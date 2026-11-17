#include "Engine/World/Terrain.hpp"
#include <algorithm>
#include <cmath>
#include <limits>
#include <stdexcept>
namespace Engine::World {
void TerrainTile::Validate() const {
    if (samples < 5 || samples > 1025 || heights.size() != samples * samples ||
        !std::isfinite(spacing) || spacing <= 0)
        throw std::invalid_argument("invalid heightfield dimensions");
    for (float h : heights)
        if (!std::isfinite(h) || std::abs(h) > 100000)
            throw std::invalid_argument("invalid height sample");
}
float TerrainTile::Height(float x, float z) const {
    Validate();
    if (!std::isfinite(x) || !std::isfinite(z))
        throw std::invalid_argument("invalid height coordinate");
    x = std::clamp(x / spacing, 0.0f, float(samples - 1));
    z = std::clamp(z / spacing, 0.0f, float(samples - 1));
    const auto ix = std::min(std::size_t(x), samples - 2),
               iz = std::min(std::size_t(z), samples - 2);
    const float a = x - float(ix), b = z - float(iz);
    const auto h00 = heights[iz * samples + ix], h10 = heights[iz * samples + ix + 1],
               h01 = heights[(iz + 1) * samples + ix], h11 = heights[(iz + 1) * samples + ix + 1];
    return b <= a ? h00 * (1 - a) + h10 * (a - b) + h11 * b
                  : h00 * (1 - b) + h11 * a + h01 * (b - a);
}
Render3D::MeshData TerrainTile::Mesh(std::size_t step, float skirt) const {
    Validate();
    if (step == 0 || step > samples - 1 || !std::isfinite(skirt) || skirt < 0)
        throw std::invalid_argument("invalid terrain LOD");
    std::vector<std::size_t> coords;
    for (std::size_t x = 0; x < samples - 1; x += step)
        coords.push_back(x);
    coords.push_back(samples - 1);
    Render3D::MeshData mesh;
    const auto count = coords.size();
    for (auto z : coords)
        for (auto x : coords) {
            Render3D::Vertex v;
            v.position = {float(x) * spacing, heights[z * samples + x], float(z) * spacing};
            const auto x0 = x ? x - 1 : x, x1 = std::min(samples - 1, x + 1), z0 = z ? z - 1 : z,
                       z1 = std::min(samples - 1, z + 1);
            v.normal = Normalize(Vec3{-(heights[z * samples + x1] - heights[z * samples + x0]) /
                                          float(x1 - x0) / spacing,
                                      1,
                                      -(heights[z1 * samples + x] - heights[z0 * samples + x]) /
                                          float(z1 - z0) / spacing});
            v.uv = {float(x) / float(samples - 1), float(z) / float(samples - 1)};
            mesh.vertices.push_back(v);
            mesh.bounds.Include(v.position);
        }
    for (std::size_t z = 0; z + 1 < count; ++z)
        for (std::size_t x = 0; x + 1 < count; ++x) {
            const auto a = std::uint32_t(z * count + x), b = a + 1, c = a + std::uint32_t(count),
                       d = c + 1;
            mesh.indices.insert(mesh.indices.end(), {a, d, b, a, c, d});
        }
    if (skirt > 0) {
        std::vector<std::size_t> edge;
        for (std::size_t x = 0; x < count; ++x)
            edge.push_back(x);
        for (std::size_t z = 1; z < count; ++z)
            edge.push_back(z * count + count - 1);
        for (std::size_t x = count - 1; x-- > 0;)
            edge.push_back((count - 1) * count + x);
        for (std::size_t z = count - 1; --z > 0;)
            edge.push_back(z * count);
        for (std::size_t i = 0; i < edge.size(); ++i) {
            const auto j = (i + 1) % edge.size();
            const auto base = std::uint32_t(mesh.vertices.size());
            auto a = mesh.vertices[edge[i]], b = mesh.vertices[edge[j]], c = a, d = b;
            c.position.y -= skirt;
            d.position.y -= skirt;
            const Vec3 n = Normalize(Cross(b.position - a.position, c.position - a.position));
            a.normal = b.normal = c.normal = d.normal = n;
            mesh.vertices.insert(mesh.vertices.end(), {a, b, c, d});
            mesh.indices.insert(mesh.indices.end(),
                                {base, base + 1, base + 2, base + 1, base + 3, base + 2});
            mesh.bounds.Include(c.position);
            mesh.bounds.Include(d.position);
        }
    }
    return mesh;
}
float TerrainTile::Error(std::size_t step) const {
    Validate();
    if (step == 0 || step > samples - 1)
        throw std::invalid_argument("invalid terrain error LOD");
    float error = 0;
    for (std::size_t z = 0; z < samples; ++z)
        for (std::size_t x = 0; x < samples; ++x) {
            const auto x0 = (x == samples - 1 ? (x - 1) / step * step : x / step * step),
                       z0 = (z == samples - 1 ? (z - 1) / step * step : z / step * step);
            const auto x1 = std::min(x0 + step, samples - 1), z1 = std::min(z0 + step, samples - 1);
            const float a = float(x - x0) / float(x1 - x0), b = float(z - z0) / float(z1 - z0);
            const auto h00 = heights[z0 * samples + x0], h10 = heights[z0 * samples + x1],
                       h01 = heights[z1 * samples + x0], h11 = heights[z1 * samples + x1];
            const float h = b <= a ? h00 * (1 - a) + h10 * (a - b) + h11 * b
                                   : h00 * (1 - b) + h11 * a + h01 * (b - a);
            error = std::max(error, std::abs(h - heights[z * samples + x]));
        }
    return error;
}
std::size_t SelectLod(const std::vector<LodLevel> &levels, float distance, float fov, int height,
                      float threshold, std::size_t previous, float hysteresis) {
    if (levels.empty() || previous >= levels.size() || !std::isfinite(distance) || distance < 0 ||
        !std::isfinite(fov) || fov <= 0 || fov >= 3.14f || height <= 0 ||
        !std::isfinite(threshold) || threshold <= 0 || !std::isfinite(hysteresis) ||
        hysteresis < 0 || hysteresis >= 1)
        throw std::invalid_argument("invalid LOD parameters");
    float last = -1;
    for (auto level : levels) {
        if (!std::isfinite(level.geometricError) || level.geometricError < last ||
            level.geometricError < 0)
            throw std::invalid_argument("invalid LOD errors");
        last = level.geometricError;
    }
    const float focal = float(height) / (2 * std::tan(fov * .5f)),
                scale = focal / std::max(distance, .001f);
    std::size_t selected = 0;
    for (std::size_t i = 1; i < levels.size(); ++i)
        if (levels[i].geometricError * scale <=
            threshold * (i > previous ? 1 - hysteresis : 1 + hysteresis))
            selected = i;
    return selected;
}
bool HierarchicalLod::Update(float distance) {
    if (!std::isfinite(distance) || distance < 0 || !std::isfinite(switchDistance) ||
        !std::isfinite(hysteresis) || hysteresis < 0 || switchDistance <= hysteresis)
        throw std::invalid_argument("invalid HLOD distance");
    if (aggregate && distance < switchDistance - hysteresis)
        aggregate = false;
    else if (!aggregate && distance > switchDistance + hysteresis)
        aggregate = true;
    return aggregate;
}
} // namespace Engine::World
