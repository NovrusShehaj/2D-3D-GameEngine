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
std::shared_ptr<CellPayload> DecodeCell(const std::vector<unsigned char> &bytes,
                                        std::size_t maxPayloadBytes) {
    std::size_t i = 0;
    if (Get(bytes, i) != 0x314c4543)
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
} // namespace Engine::World
