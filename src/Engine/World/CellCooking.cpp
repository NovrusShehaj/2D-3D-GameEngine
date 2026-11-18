#include "Engine/World/WorldStreaming.hpp"
#include <cmath>
#include <cstring>
#include <stdexcept>
namespace Engine::World {
namespace {
void Put(std::vector<unsigned char> &b, std::uint32_t v) {
    for (unsigned i = 0; i < 4; ++i)
        b.push_back(static_cast<unsigned char>((v >> (i * 8)) & 255));
}
void Float(std::vector<unsigned char> &b, float f) {
    std::uint32_t v;
    std::memcpy(&v, &f, 4);
    Put(b, v);
}
std::uint32_t Get(const std::vector<unsigned char> &b, std::size_t &i) {
    if (i > b.size() || b.size() - i < 4)
        throw std::runtime_error("truncated cooked cell");
    std::uint32_t v = 0;
    for (unsigned j = 0; j < 4; ++j)
        v |= std::uint32_t(b[i++]) << (j * 8);
    return v;
}
float GetFloat(const std::vector<unsigned char> &b, std::size_t &i) {
    auto v = Get(b, i);
    float f;
    std::memcpy(&f, &v, 4);
    if (!std::isfinite(f))
        throw std::runtime_error("nonfinite cooked cell");
    return f;
}
Render3D::MeshData Prop(bool roof) {
    Render3D::MeshData m;
    const Vec3 points[] = {{-1, 0, -1}, {1, 0, -1}, {1, 2, -1}, {-1, 2, -1},
                           {-1, 0, 1},  {1, 0, 1},  {1, 2, 1},  {-1, 2, 1}};
    const unsigned faces[6][4] = {{1, 2, 6, 5}, {4, 7, 3, 0}, {3, 7, 6, 2},
                                  {0, 1, 5, 4}, {5, 6, 7, 4}, {0, 3, 2, 1}};
    for (const auto &face : faces) {
        const auto base = std::uint32_t(m.vertices.size());
        const auto n =
            Normalize(Cross(points[face[1]] - points[face[0]], points[face[2]] - points[face[0]]));
        for (auto i : face) {
            Render3D::Vertex v;
            v.position = points[i];
            v.normal = n;
            v.color[0] = .65f;
            v.color[1] = .45f;
            v.color[2] = .25f;
            v.color[3] = 1;
            m.vertices.push_back(v);
            m.bounds.Include(v.position);
        }
        m.indices.insert(m.indices.end(), {base, base + 1, base + 2, base, base + 2, base + 3});
    }
    if (roof) {
        const Vec3 roofPoints[] = {{-1.2f, 2, -1.2f}, {1.2f, 2, -1.2f}, {0, 3, -1.2f},
                                   {-1.2f, 2, 1.2f},  {1.2f, 2, 1.2f},  {0, 3, 1.2f}};
        const unsigned tris[][3] = {{0, 2, 1}, {3, 4, 5}, {0, 3, 5},
                                    {0, 5, 2}, {1, 2, 5}, {1, 5, 4}};
        for (auto &t : tris) {
            const auto base = std::uint32_t(m.vertices.size());
            const auto n = Normalize(
                Cross(roofPoints[t[1]] - roofPoints[t[0]], roofPoints[t[2]] - roofPoints[t[0]]));
            for (auto i : t) {
                Render3D::Vertex v;
                v.position = roofPoints[i];
                v.normal = n;
                v.color[0] = .35f;
                v.color[1] = .2f;
                v.color[2] = .15f;
                v.color[3] = 1;
                m.vertices.push_back(v);
                m.bounds.Include(v.position);
            }
            m.indices.insert(m.indices.end(), {base, base + 1, base + 2});
        }
    }
    return m;
}
void AddBox(Render3D::MeshData &m, Vec3 center, Vec3 half, float yaw, Vec3 color) {
    const float c = std::cos(yaw), s = std::sin(yaw);
    const auto place = [&](Vec3 p) {
        return Vec3{center.x + p.x * c + p.z * s, center.y + p.y, center.z - p.x * s + p.z * c};
    };
    const auto turn = [&](Vec3 n) { return Vec3{n.x * c + n.z * s, n.y, -n.x * s + n.z * c}; };
    const Vec3 p[8] = {{-half.x, -half.y, -half.z}, {half.x, -half.y, -half.z},
                       {half.x, half.y, -half.z},   {-half.x, half.y, -half.z},
                       {-half.x, -half.y, half.z},  {half.x, -half.y, half.z},
                       {half.x, half.y, half.z},    {-half.x, half.y, half.z}};
    const unsigned faces[6][4] = {{1, 2, 6, 5}, {4, 7, 3, 0}, {3, 7, 6, 2},
                                  {0, 1, 5, 4}, {5, 6, 7, 4}, {0, 3, 2, 1}};
    for (const auto &f : faces) {
        const auto base = std::uint32_t(m.vertices.size());
        const auto n = turn(Normalize(Cross(p[f[1]] - p[f[0]], p[f[2]] - p[f[0]])));
        for (auto i : f) {
            Render3D::Vertex v;
            v.position = place(p[i]);
            v.normal = n;
            v.color[0] = color.x;
            v.color[1] = color.y;
            v.color[2] = color.z;
            v.color[3] = 1;
            m.vertices.push_back(v);
            m.bounds.Include(v.position);
        }
        m.indices.insert(m.indices.end(), {base, base + 1, base + 2, base, base + 2, base + 3});
    }
}
void AddRoof(Render3D::MeshData &m, Vec3 center, Vec3 half, float yaw, Vec3 color) {
    const float c = std::cos(yaw), s = std::sin(yaw), h = std::max(.8f, half.x * .45f);
    const auto place = [&](Vec3 p) {
        return Vec3{center.x + p.x * c + p.z * s, center.y + p.y, center.z - p.x * s + p.z * c};
    };
    const Vec3 r[6] = {
        {-half.x - .3f, 0, -half.z - .3f}, {half.x + .3f, 0, -half.z - .3f}, {0, h, -half.z - .3f},
        {-half.x - .3f, 0, half.z + .3f},  {half.x + .3f, 0, half.z + .3f},  {0, h, half.z + .3f}};
    const unsigned tris[8][3] = {{0, 2, 1}, {3, 4, 5}, {0, 3, 5}, {0, 5, 2},
                                 {1, 2, 5}, {1, 5, 4}, {0, 1, 4}, {0, 4, 3}};
    for (const auto &t : tris) {
        const auto base = std::uint32_t(m.vertices.size());
        const auto a = place(r[t[0]]), b = place(r[t[1]]), d = place(r[t[2]]);
        const auto n = Normalize(Cross(b - a, d - a));
        for (auto p : {a, b, d}) {
            Render3D::Vertex v;
            v.position = p;
            v.normal = n;
            v.color[0] = color.x;
            v.color[1] = color.y;
            v.color[2] = color.z;
            v.color[3] = 1;
            m.vertices.push_back(v);
            m.bounds.Include(v.position);
        }
        m.indices.insert(m.indices.end(), {base, base + 1, base + 2});
    }
}
float Shade(Vec3 p) {
    const float h = std::sin(p.x * 12.9898f + p.z * 78.233f) * 43758.5453f;
    return .85f + .15f * (h - std::floor(h));
}
// Cell-space geometry of one typed prop (bodies at ground level + half height).
void AddProp(Render3D::MeshData &m, const CellProp &p, bool detailed) {
    const float k = Shade(p.position);
    const Vec3 base{p.position.x, p.position.y + p.halfExtents.y, p.position.z};
    switch (p.kind) {
    case PropKind::House:
        AddBox(m, base, p.halfExtents, p.yaw, Vec3{.78f, .62f, .48f} * k);
        if (detailed)
            AddRoof(m, {p.position.x, p.position.y + p.halfExtents.y * 2, p.position.z},
                    p.halfExtents, p.yaw, Vec3{.45f, .2f, .16f} * k);
        break;
    case PropKind::Block:
        AddBox(m, base, p.halfExtents, p.yaw, Vec3{.7f, .68f, .64f} * k);
        if (detailed)
            AddBox(m, {base.x, base.y + p.halfExtents.y + .3f, base.z},
                   {p.halfExtents.x * .4f, .3f, p.halfExtents.z * .4f}, p.yaw,
                   Vec3{.4f, .4f, .42f});
        break;
    case PropKind::Tower:
        AddBox(m, base, p.halfExtents, p.yaw, Vec3{.55f, .62f, .7f} * k);
        break;
    case PropKind::Tree:
        AddBox(m, {base.x, p.position.y + p.halfExtents.y * .35f, base.z},
               {.18f, p.halfExtents.y * .35f, .18f}, p.yaw, {.35f, .24f, .14f});
        AddBox(m, {base.x, p.position.y + p.halfExtents.y * 1.3f, base.z},
               {p.halfExtents.x, p.halfExtents.y * .65f, p.halfExtents.z}, p.yaw + .4f,
               Vec3{.18f, .42f, .16f} * k);
        break;
    case PropKind::Lamp:
        AddBox(m, base, {.07f, p.halfExtents.y, .07f}, p.yaw, {.2f, .2f, .22f});
        AddBox(m, {base.x, p.position.y + p.halfExtents.y * 2, base.z}, {.25f, .08f, .25f}, p.yaw,
               {.95f, .9f, .7f});
        break;
    }
}
std::size_t CpuMesh(const Render3D::MeshData &m) {
    return m.vertices.capacity() * sizeof(Render3D::Vertex) +
           m.indices.capacity() * sizeof(std::uint32_t);
}
std::size_t GpuMesh(const Render3D::MeshData &m) {
    return m.vertices.size() * sizeof(Render3D::Vertex) + m.indices.size() * sizeof(std::uint32_t);
}
} // namespace
std::vector<unsigned char> CookCell(const TerrainTile &t, const std::vector<Vec3> &props) {
    t.Validate();
    if (t.samples > 65 || props.size() > 64)
        throw std::invalid_argument("cell cooking limits exceeded");
    std::vector<unsigned char> b;
    Put(b, 0x314c4543);
    Put(b, std::uint32_t(t.samples));
    Float(b, t.spacing);
    Put(b, std::uint32_t(props.size()));
    for (float h : t.heights)
        Float(b, h);
    for (auto v : props) {
        if (!IsFinite(v))
            throw std::invalid_argument("invalid cell prop");
        Float(b, v.x);
        Float(b, v.y);
        Float(b, v.z);
    }
    return b;
}
std::vector<unsigned char> CookCell(const TerrainTile &t, const std::vector<CellProp> &props,
                                    const std::vector<Surface> &surface) {
    t.Validate();
    if (t.samples > 65 || props.size() > 256 ||
        (!surface.empty() && surface.size() != t.samples * t.samples))
        throw std::invalid_argument("cell cooking limits exceeded");
    const float extent = float(t.samples - 1) * t.spacing;
    std::vector<unsigned char> b;
    Put(b, 0x324c4543);
    Put(b, std::uint32_t(t.samples));
    Float(b, t.spacing);
    Put(b, std::uint32_t(props.size()));
    Put(b, surface.empty() ? 0u : 1u);
    for (float h : t.heights)
        Float(b, h);
    if (!surface.empty()) {
        for (auto v : surface) {
            if (static_cast<unsigned>(v) > 4)
                throw std::invalid_argument("invalid cell surface");
            b.push_back(static_cast<unsigned char>(v));
        }
        while (b.size() % 4)
            b.push_back(0);
    }
    for (const auto &p : props) {
        if (static_cast<unsigned>(p.kind) > 4 || !IsFinite(p.position) ||
            !IsFinite(p.halfExtents) || !std::isfinite(p.yaw) || p.position.x < 0 ||
            p.position.z < 0 || p.position.x > extent || p.position.z > extent ||
            p.halfExtents.x <= 0 || p.halfExtents.y <= 0 || p.halfExtents.z <= 0 ||
            p.halfExtents.x > 64 || p.halfExtents.y > 128 || p.halfExtents.z > 64)
            throw std::invalid_argument("invalid typed cell prop");
        Put(b, static_cast<std::uint32_t>(p.kind));
        for (float v : {p.position.x, p.position.y, p.position.z, p.yaw, p.halfExtents.x,
                        p.halfExtents.y, p.halfExtents.z})
            Float(b, v);
    }
    return b;
}
namespace {
std::shared_ptr<CellPayload> DecodeCellV2(const std::vector<unsigned char> &bytes,
                                          std::size_t maxPayloadBytes);
}
std::shared_ptr<CellPayload> DecodeCell(const std::vector<unsigned char> &bytes,
                                        std::size_t maxPayloadBytes) {
    std::size_t i = 0;
    const auto magic = Get(bytes, i);
    if (magic == 0x324c4543)
        return DecodeCellV2(bytes, maxPayloadBytes);
    if (magic != 0x314c4543)
        throw std::runtime_error("unsupported cooked cell");
    auto p = std::make_shared<CellPayload>();
    p->terrain.samples = Get(bytes, i);
    p->terrain.spacing = GetFloat(bytes, i);
    const auto props = Get(bytes, i);
    const auto count = p->terrain.samples;
    if (count < 5 || count > 65 || props > 64 ||
        bytes.size() != 16 + count * count * 4 + props * 12)
        throw std::runtime_error("invalid cooked cell size");
    const auto capacity = [](std::size_t n) {
        std::size_t power = 1;
        while (power < n)
            power *= 2;
        return power;
    };
    std::size_t upper = 16384 + count * count * 8 + std::size_t(props) * 8192;
    for (std::size_t step : {1u, 2u, 4u}) {
        const auto n = (count - 2 + step) / step + 1;
        const auto vertices = n * n + 16 * (n - 1), indices = 6 * (n - 1) * (n - 1) + 24 * (n - 1);
        upper += (capacity(vertices) + vertices) * sizeof(Render3D::Vertex) +
                 (capacity(indices) + indices) * sizeof(std::uint32_t);
    }
    if (upper > maxPayloadBytes)
        throw std::runtime_error("cooked cell decoded reservation exceeds budget");
    for (std::size_t j = 0; j < count * count; ++j)
        p->terrain.heights.push_back(GetFloat(bytes, i));
    p->terrain.Validate();
    const float extent = float(count - 1) * p->terrain.spacing;
    for (std::uint32_t j = 0; j < props; ++j) {
        Vec3 v{GetFloat(bytes, i), GetFloat(bytes, i), GetFloat(bytes, i)};
        if (v.x < 0 || v.z < 0 || v.x > extent || v.z > extent || std::abs(v.y) > 100000)
            throw std::runtime_error("prop outside cell");
        p->props.push_back(v);
    }
    Render3D::Material material;
    material.baseColor = {1, 1, 1, 1};
    material.metallic = 0;
    material.roughness = .9f;
    material.doubleSided = true;
    for (std::size_t step : {1u, 2u, 4u}) {
        Render3D::ModelData data;
        data.materials.push_back(material);
        auto mesh = p->terrain.Mesh(step);
        for (auto &v : mesh.vertices) {
            v.color[0] = .25f;
            v.color[1] = .5f;
            v.color[2] = .18f;
            v.color[3] = 1;
        }
        data.meshes.push_back(std::move(mesh));
        p->terrainLods.push_back(std::move(data));
        const auto error = p->terrain.Error(step);
        p->lodErrors.push_back(
            {p->lodErrors.empty() ? error : std::max(error, p->lodErrors.back().geometricError)});
    }
    p->detailedProp.materials.push_back(material);
    p->detailedProp.meshes.push_back(Prop(true));
    p->aggregateProps.materials.push_back(material);
    Render3D::MeshData aggregate;
    const auto proxy = Prop(false);
    for (auto position : p->props) {
        const auto base = std::uint32_t(aggregate.vertices.size());
        for (auto v : proxy.vertices) {
            v.position.y *= 1.5f;
            v.position += position;
            aggregate.bounds.Include(v.position);
            aggregate.vertices.push_back(v);
        }
        for (auto n : proxy.indices)
            aggregate.indices.push_back(base + n);
    }
    // Empty prop groups need no GPU mesh.
    if (!aggregate.vertices.empty())
        p->aggregateProps.meshes.push_back(std::move(aggregate));
    p->cpuBytes = sizeof(CellPayload) + p->terrain.heights.capacity() * sizeof(float) +
                  p->props.capacity() * sizeof(Vec3);
    const auto add = [&](const auto &data) {
        for (auto &m : data.meshes) {
            p->cpuBytes += CpuMesh(m);
            p->gpuBytes += GpuMesh(m);
        }
    };
    for (const auto &data : p->terrainLods)
        add(data);
    add(p->detailedProp);
    add(p->aggregateProps);
    return p;
}
namespace {
Vec3 SurfaceColour(Surface s) {
    switch (s) {
    case Surface::Road:
        return {.16f, .16f, .18f};
    case Surface::Sidewalk:
        return {.56f, .55f, .52f};
    case Surface::Plaza:
        return {.64f, .58f, .48f};
    case Surface::Dirt:
        return {.45f, .36f, .25f};
    default:
        return {.25f, .5f, .18f};
    }
}
std::shared_ptr<CellPayload> DecodeCellV2(const std::vector<unsigned char> &bytes,
                                          std::size_t maxPayloadBytes) {
    std::size_t i = 4;
    auto p = std::make_shared<CellPayload>();
    p->version = 2;
    p->terrain.samples = Get(bytes, i);
    p->terrain.spacing = GetFloat(bytes, i);
    const auto props = Get(bytes, i), hasSurface = Get(bytes, i);
    const auto count = p->terrain.samples;
    if (count < 5 || count > 65 || props > 256 || hasSurface > 1)
        throw std::runtime_error("invalid cooked cell header");
    const std::size_t surfaceBytes = hasSurface ? (count * count + 3) / 4 * 4 : 0;
    if (bytes.size() != 20 + count * count * 4 + surfaceBytes + std::size_t(props) * 32)
        throw std::runtime_error("invalid cooked cell size");
    const auto capacity = [](std::size_t n) {
        std::size_t power = 1;
        while (power < n)
            power *= 2;
        return power;
    };
    std::size_t upper = 16384 + count * count * 9 + std::size_t(props) * 4096;
    for (std::size_t step : {1u, 2u, 4u}) {
        const auto n = (count - 2 + step) / step + 1;
        const auto vertices = n * n + 16 * (n - 1), indices = 6 * (n - 1) * (n - 1) + 24 * (n - 1);
        upper += (capacity(vertices) + vertices) * sizeof(Render3D::Vertex) +
                 (capacity(indices) + indices) * sizeof(std::uint32_t);
    }
    // Detailed and aggregate prop meshes: at most 72 vertices / 108 indices each.
    upper += 2 * (capacity(props * 72 + 1) * 2 * sizeof(Render3D::Vertex) +
                  capacity(props * 108 + 1) * 2 * sizeof(std::uint32_t));
    if (upper > maxPayloadBytes)
        throw std::runtime_error("cooked cell decoded reservation exceeds budget");
    for (std::size_t j = 0; j < count * count; ++j)
        p->terrain.heights.push_back(GetFloat(bytes, i));
    p->terrain.Validate();
    if (hasSurface) {
        for (std::size_t j = 0; j < count * count; ++j) {
            const auto v = bytes[i + j];
            if (v > 4)
                throw std::runtime_error("invalid cell surface");
            p->surface.push_back(static_cast<Surface>(v));
        }
        i += surfaceBytes;
    } else
        p->surface.assign(count * count, Surface::Grass);
    const float extent = float(count - 1) * p->terrain.spacing;
    for (std::uint32_t j = 0; j < props; ++j) {
        CellProp prop;
        const auto kind = Get(bytes, i);
        if (kind > 4)
            throw std::runtime_error("invalid typed cell prop");
        prop.kind = static_cast<PropKind>(kind);
        prop.position = {GetFloat(bytes, i), GetFloat(bytes, i), GetFloat(bytes, i)};
        prop.yaw = GetFloat(bytes, i);
        prop.halfExtents = {GetFloat(bytes, i), GetFloat(bytes, i), GetFloat(bytes, i)};
        if (prop.position.x < 0 || prop.position.z < 0 || prop.position.x > extent ||
            prop.position.z > extent || std::abs(prop.position.y) > 100000 ||
            prop.halfExtents.x <= 0 || prop.halfExtents.y <= 0 || prop.halfExtents.z <= 0 ||
            prop.halfExtents.x > 64 || prop.halfExtents.y > 128 || prop.halfExtents.z > 64)
            throw std::runtime_error("typed prop outside cell");
        p->typedProps.push_back(prop);
        p->props.push_back(prop.position);
    }
    Render3D::Material material;
    material.metallic = 0;
    material.roughness = .9f;
    material.doubleSided = true;
    const auto sample = [&](float x, float z) {
        const auto clampIndex = [&](float v) {
            return std::min<std::size_t>(
                count - 1, std::size_t(std::max(0.0f, std::round(v / p->terrain.spacing))));
        };
        return p->surface[clampIndex(z) * count + clampIndex(x)];
    };
    for (std::size_t step : {1u, 2u, 4u}) {
        Render3D::ModelData data;
        data.materials.push_back(material);
        auto mesh = p->terrain.Mesh(step);
        for (auto &v : mesh.vertices) {
            const auto colour = SurfaceColour(sample(v.position.x, v.position.z));
            v.color[0] = colour.x;
            v.color[1] = colour.y;
            v.color[2] = colour.z;
            v.color[3] = 1;
        }
        data.meshes.push_back(std::move(mesh));
        p->terrainLods.push_back(std::move(data));
        const auto error = p->terrain.Error(step);
        p->lodErrors.push_back(
            {p->lodErrors.empty() ? error : std::max(error, p->lodErrors.back().geometricError)});
    }
    Render3D::MeshData detailed, aggregate;
    for (const auto &prop : p->typedProps) {
        AddProp(detailed, prop, true);
        if (prop.kind == PropKind::House || prop.kind == PropKind::Block ||
            prop.kind == PropKind::Tower)
            AddProp(aggregate, prop, false);
    }
    if (!detailed.vertices.empty()) {
        p->detailedProp.materials.push_back(material);
        p->detailedProp.meshes.push_back(std::move(detailed));
    }
    if (!aggregate.vertices.empty()) {
        p->aggregateProps.materials.push_back(material);
        p->aggregateProps.meshes.push_back(std::move(aggregate));
    }
    p->cpuBytes = sizeof(CellPayload) + p->terrain.heights.capacity() * sizeof(float) +
                  p->props.capacity() * sizeof(Vec3) + p->typedProps.capacity() * sizeof(CellProp) +
                  p->surface.capacity();
    const auto add = [&](const auto &data) {
        for (auto &m : data.meshes) {
            p->cpuBytes += CpuMesh(m);
            p->gpuBytes += GpuMesh(m);
        }
    };
    for (const auto &data : p->terrainLods)
        add(data);
    add(p->detailedProp);
    add(p->aggregateProps);
    return p;
}
} // namespace
} // namespace Engine::World
