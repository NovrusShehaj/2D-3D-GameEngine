#include "Engine/Render3D/OcclusionCulling.hpp"
#include <algorithm>
#include <cmath>
#include <stdexcept>
namespace Engine::Render3D {
namespace {
struct Clip {
    float x, y, z, w;
};
Clip Project(const Mat4 &m, Vec3 p) {
    return {m.m[0] * p.x + m.m[4] * p.y + m.m[8] * p.z + m.m[12],
            m.m[1] * p.x + m.m[5] * p.y + m.m[9] * p.z + m.m[13],
            m.m[2] * p.x + m.m[6] * p.y + m.m[10] * p.z + m.m[14],
            m.m[3] * p.x + m.m[7] * p.y + m.m[11] * p.z + m.m[15]};
}
std::array<Vec3, 8> Corners(const Bounds3D &b) {
    return {{{b.min.x, b.min.y, b.min.z},
             {b.max.x, b.min.y, b.min.z},
             {b.max.x, b.max.y, b.min.z},
             {b.min.x, b.max.y, b.min.z},
             {b.min.x, b.min.y, b.max.z},
             {b.max.x, b.min.y, b.max.z},
             {b.max.x, b.max.y, b.max.z},
             {b.min.x, b.max.y, b.max.z}}};
}
// Converts after clamping in float, so huge screen coordinates (boxes grazing
// the near plane) or NaN never reach an out-of-range int conversion.
int Texel(float v, int lo, int hi) {
    if (!(v > float(lo)))
        return lo;
    return v < float(hi) ? static_cast<int>(v) : hi;
}
float Edge(float ax, float ay, float bx, float by, float px, float py) {
    return (bx - ax) * (py - ay) - (by - ay) * (px - ax);
}
} // namespace
OcclusionBuffer::OcclusionBuffer(int width, int height) : m_Width(width), m_Height(height) {
    if (width < 8 || height < 8 || width > 2048 || height > 2048)
        throw std::invalid_argument("invalid occlusion buffer size");
    m_Levels.emplace_back(static_cast<std::size_t>(width * height), 1.0f);
    m_Sizes.push_back({width, height});
}
void OcclusionBuffer::Begin(const Mat4 &viewProjection) {
    for (float v : viewProjection.m)
        if (!std::isfinite(v))
            throw std::invalid_argument("invalid occlusion view-projection");
    m_ViewProjection = viewProjection;
    m_Levels.resize(1);
    m_Sizes.resize(1);
    std::fill(m_Levels[0].begin(), m_Levels[0].end(), 1.0f);
    m_Finished = false;
    m_Stats = {};
}
void OcclusionBuffer::AddOccluder(const Bounds3D &local, const Mat4 &transform) {
    if (!local.IsValid())
        throw std::invalid_argument("invalid occluder bounds");
    for (float v : transform.m)
        if (!std::isfinite(v))
            throw std::invalid_argument("invalid occluder transform");
    m_Finished = false;
    std::array<float, 8> sx{}, sy{}, depth{};
    const auto corners = Corners(local);
    for (std::size_t i = 0; i < 8; ++i) {
        const auto c = Project(m_ViewProjection, TransformPoint(transform, corners[i]));
        if (!(c.w > 1e-4f) || c.z < -c.w) {
            ++m_Stats.skippedOccluders; // crosses the near plane: never over-occlude
            return;
        }
        sx[i] = (c.x / c.w * .5f + .5f) * float(m_Width);
        sy[i] = (c.y / c.w * .5f + .5f) * float(m_Height);
        depth[i] = std::clamp(c.z / c.w * .5f + .5f, 0.0f, 1.0f);
    }
    ++m_Stats.occluders;
    static constexpr int faces[6][4] = {{0, 1, 2, 3}, {5, 4, 7, 6}, {4, 0, 3, 7},
                                        {1, 5, 6, 2}, {3, 2, 6, 7}, {4, 5, 1, 0}};
    auto &level = m_Levels[0];
    for (const auto &f : faces) {
        float area = 0;
        for (int k = 0; k < 4; ++k) {
            const auto a = static_cast<std::size_t>(f[k]),
                       b = static_cast<std::size_t>(f[(k + 1) % 4]);
            area += sx[a] * sy[b] - sx[b] * sy[a];
        }
        if (std::abs(area) < 1e-6f)
            continue;
        const float sign = area > 0 ? 1.0f : -1.0f;
        float far = 0, minX = 1e30f, maxX = -1e30f, minY = 1e30f, maxY = -1e30f;
        for (int k : f) {
            far = std::max(far, depth[static_cast<std::size_t>(k)]);
            minX = std::min(minX, sx[static_cast<std::size_t>(k)]);
            maxX = std::max(maxX, sx[static_cast<std::size_t>(k)]);
            minY = std::min(minY, sy[static_cast<std::size_t>(k)]);
            maxY = std::max(maxY, sy[static_cast<std::size_t>(k)]);
        }
        const int x0 = Texel(std::floor(minX), 0, m_Width - 1),
                  x1 = Texel(std::ceil(maxX), 0, m_Width - 1),
                  y0 = Texel(std::floor(minY), 0, m_Height - 1),
                  y1 = Texel(std::ceil(maxY), 0, m_Height - 1);
        const auto inside = [&](float px, float py) {
            for (int k = 0; k < 4; ++k) {
                const auto a = static_cast<std::size_t>(f[k]),
                           b = static_cast<std::size_t>(f[(k + 1) % 4]);
                if (Edge(sx[a], sy[a], sx[b], sy[b], px, py) * sign < 0)
                    return false;
            }
            return true;
        };
        if (x1 < x0 || y1 < y0)
            continue;
        // Texel corners are shared: evaluate each once, then require all four.
        const int cw = x1 - x0 + 2;
        std::vector<unsigned char> corner(static_cast<std::size_t>(cw * (y1 - y0 + 2)));
        for (int y = y0; y <= y1 + 1; ++y)
            for (int x = x0; x <= x1 + 1; ++x)
                corner[static_cast<std::size_t>((y - y0) * cw + (x - x0))] =
                    inside(float(x), float(y)) ? 1 : 0;
        for (int y = y0; y <= y1; ++y)
            for (int x = x0; x <= x1; ++x) {
                const auto c = static_cast<std::size_t>((y - y0) * cw + (x - x0));
                if (!corner[c] || !corner[c + 1] || !corner[c + static_cast<std::size_t>(cw)] ||
                    !corner[c + static_cast<std::size_t>(cw) + 1])
                    continue; // only fully covered texels occlude
                auto &d = level[static_cast<std::size_t>(y * m_Width + x)];
                d = std::min(d, far);
            }
    }
}
void OcclusionBuffer::Finish() {
    m_Levels.resize(1);
    m_Sizes.resize(1);
    while (m_Sizes.back().first > 1 || m_Sizes.back().second > 1) {
        const auto [w, h] = m_Sizes.back();
        const int nw = std::max(1, (w + 1) / 2), nh = std::max(1, (h + 1) / 2);
        std::vector<float> next(static_cast<std::size_t>(nw * nh), 0.0f);
        const auto &prev = m_Levels.back();
        for (int y = 0; y < nh; ++y)
            for (int x = 0; x < nw; ++x) {
                float m = 0;
                for (int dy = 0; dy < 2; ++dy)
                    for (int dx = 0; dx < 2; ++dx) {
                        const int px = std::min(w - 1, x * 2 + dx),
                                  py = std::min(h - 1, y * 2 + dy);
                        m = std::max(m, prev[static_cast<std::size_t>(py * w + px)]);
                    }
                next[static_cast<std::size_t>(y * nw + x)] = m;
            }
        m_Levels.push_back(std::move(next));
        m_Sizes.push_back({nw, nh});
    }
    m_Finished = true;
}
bool OcclusionBuffer::IsVisible(const Bounds3D &world) {
    if (!world.IsValid())
        throw std::invalid_argument("invalid occludee bounds");
    if (!m_Finished)
        Finish();
    ++m_Stats.tests;
    float minX = 1e30f, maxX = -1e30f, minY = 1e30f, maxY = -1e30f, nearest = 1;
    for (const auto &p : Corners(world)) {
        const auto c = Project(m_ViewProjection, p);
        if (!(c.w > 1e-4f) || c.z < -c.w)
            return true; // reaches behind the near plane
        const float x = (c.x / c.w * .5f + .5f) * float(m_Width),
                    y = (c.y / c.w * .5f + .5f) * float(m_Height);
        minX = std::min(minX, x);
        maxX = std::max(maxX, x);
        minY = std::min(minY, y);
        maxY = std::max(maxY, y);
        nearest = std::min(nearest, c.z / c.w * .5f + .5f);
    }
    if (maxX < 0 || maxY < 0 || minX > float(m_Width) || minY > float(m_Height))
        return true; // outside the buffer: leave the decision to frustum culling
    int x0 = Texel(std::floor(minX), 0, m_Width - 1),
        x1 = Texel(std::ceil(maxX) - 1, 0, m_Width - 1),
        y0 = Texel(std::floor(minY), 0, m_Height - 1),
        y1 = Texel(std::ceil(maxY) - 1, 0, m_Height - 1);
    x1 = std::max(x1, x0);
    y1 = std::max(y1, y0);
    std::size_t level = 0;
    while (level + 1 < m_Levels.size() && (std::max(x1 - x0, y1 - y0) >> level) > 3)
        ++level;
    const auto [w, h] = m_Sizes[level];
    const int lx0 = x0 >> level, lx1 = std::min(w - 1, x1 >> level), ly0 = y0 >> level,
              ly1 = std::min(h - 1, y1 >> level);
    const auto &d = m_Levels[level];
    for (int y = ly0; y <= ly1; ++y)
        for (int x = lx0; x <= lx1; ++x)
            if (d[static_cast<std::size_t>(y * w + x)] >= nearest)
                return true;
    ++m_Stats.culled;
    return false;
}
float OcclusionBuffer::DepthAt(int x, int y) const {
    if (x < 0 || y < 0 || x >= m_Width || y >= m_Height)
        throw std::out_of_range("occlusion texel");
    return m_Levels[0][static_cast<std::size_t>(y * m_Width + x)];
}
} // namespace Engine::Render3D
