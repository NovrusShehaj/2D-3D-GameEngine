#include "WorldLayout.hpp"
#include "Engine/Assets/PackedArchive.hpp"
#include <algorithm>
#include <cmath>
#include <map>
#include <stdexcept>
#include <string>
namespace OpenWorld {
using namespace Engine;
namespace {
constexpr double kPi = 3.14159265358979;
double Smooth(double a, double b, double x) {
    const double t = std::clamp((x - a) / (b - a), 0.0, 1.0);
    return t * t * (3 - 2 * t);
}
std::uint32_t Hash(int x, int z, int salt) {
    auto h = static_cast<std::uint32_t>(x) * 73856093u ^ static_cast<std::uint32_t>(z) * 19349663u ^
             static_cast<std::uint32_t>(salt) * 83492791u;
    h ^= h >> 13;
    h *= 0x5bd1e995u;
    h ^= h >> 15;
    return h;
}
double Unit(std::uint32_t h) { return double(h & 0xffffff) / double(0x1000000); }
// Independent uniform value in [0, 1) per (a, b, salt).
double Random(int a, int b, int salt) { return Unit(Hash(a, b, salt)); }
struct Building {
    double x, z;
    World::CellProp prop; // position.y = ground level, x/z filled per cell
};
} // namespace
Layout::Layout(int width, int depth) : m_Width(width), m_Depth(depth) {
    if (width < 24 || depth < 24 || width > 512 || depth > 512)
        throw std::invalid_argument("OpenWorld size must be 24..512 cells");
    m_TownX = std::floor(width / 2.0 - 4) * kCellSize;
    m_TownZ = std::floor(depth / 2.0 - 4) * kCellSize;
    m_TownLevel = Hills(m_TownX + 128, m_TownZ + 128);
}
double Layout::Hills(double x, double z) const {
    return 14 + 9 * std::sin(.004 * x + 1.3) * std::cos(.0035 * z) +
           3.5 * std::sin(.013 * x + .009 * z) + 1.1 * std::sin(.05 * x) * std::sin(.043 * z);
}
bool Layout::InTown(double x, double z, double margin) const noexcept {
    return x >= m_TownX - margin && x <= m_TownX + 256 + margin && z >= m_TownZ - margin &&
           z <= m_TownZ + 256 + margin;
}
double Layout::RoadDistance(double x, double z, double *halfWidth) const {
    double best = 1e30, half = 5;
    const auto consider = [&](double d, double h) {
        if (d - h < best - half) {
            best = d;
            half = h;
        }
    };
    if (InTown(x, z)) {
        for (int i = 0; i < 4; ++i) {
            consider(std::abs(x - RoadX(i)), 5);
            consider(std::abs(z - RoadZ(i)), 5);
        }
    }
    if (x >= 96 && x <= SizeX() - 96)
        consider(std::abs(z - HighwayZ()), 6);
    if (z >= 96 && z <= SizeZ() - 96)
        consider(std::abs(x - HighwayX()), 6);
    for (const auto &[cx, cz] : {std::pair{96.0, HighwayZ()}, std::pair{SizeX() - 96, HighwayZ()},
                                 std::pair{HighwayX(), 96.0}, std::pair{HighwayX(), SizeZ() - 96}})
        consider(std::max(0.0, std::hypot(x - cx, z - cz) - 20), 6);
    if (halfWidth)
        *halfWidth = half;
    return best;
}
double Layout::Height(double x, double z) const {
    double h = Hills(x, z);
    const double t = m_TownLevel;
    const auto profile = [&](double v, double lo, double hi, double amplitude, double frequency,
                             double phase) {
        const double c = std::clamp(v, lo, hi);
        return t + amplitude * (std::sin(frequency * v + phase) - std::sin(frequency * c + phase));
    };
    const double ew = profile(x, m_TownX, m_TownX + 256, 6, .0021, .4),
                 ns = profile(z, m_TownZ, m_TownZ + 256, 5, .0019, 1.1);
    double mEW = x >= 64 && x <= SizeX() - 64 ? 1 - Smooth(10, 60, std::abs(z - HighwayZ())) : 0;
    for (double cx : {96.0, SizeX() - 96})
        mEW = std::max(mEW, 1 - Smooth(28, 70, std::hypot(x - cx, z - HighwayZ())));
    h += (ew - h) * mEW;
    double mNS = z >= 64 && z <= SizeZ() - 64 ? 1 - Smooth(10, 60, std::abs(x - HighwayX())) : 0;
    for (double cz : {96.0, SizeZ() - 96})
        mNS = std::max(mNS, 1 - Smooth(28, 70, std::hypot(x - HighwayX(), z - cz)));
    h += (ns - h) * mNS;
    const double outside = std::hypot(std::max({m_TownX - x, 0.0, x - m_TownX - 256}),
                                      std::max({m_TownZ - z, 0.0, z - m_TownZ - 256}));
    h += (t - h) * (1 - Smooth(0, 60, outside));
    return h;
}
World::Surface Layout::SurfaceAt(double x, double z) const {
    double half = 5;
    const double d = RoadDistance(x, z, &half);
    if (d <= half)
        return World::Surface::Road;
    if (InTown(x, z)) {
        if (d <= half + 3)
            return World::Surface::Sidewalk;
        if (x > RoadX(1) && x < RoadX(2) && z > RoadZ(1) && z < RoadZ(2))
            return World::Surface::Plaza;
        return World::Surface::Grass;
    }
    return d <= half + 2.5 ? World::Surface::Dirt : World::Surface::Grass;
}
namespace {
std::vector<Building> TownBuildings(const Layout &l) {
    std::vector<Building> out;
    for (int i = 0; i < 3; ++i)
        for (int j = 0; j < 3; ++j) {
            if (i == 1 && j == 1)
                continue; // central plaza
            for (int a = 0; a < 2; ++a)
                for (int b = 0; b < 2; ++b) {
                    const int bx = i * 2 + a, bz = j * 2 + b;
                    Building building;
                    building.x = l.RoadX(i) + 8 + 12 + 24 * a;
                    building.z = l.RoadZ(j) + 8 + 12 + 24 * b;
                    const double height = 5 + 23 * Random(bx, bz, 7);
                    auto &p = building.prop;
                    p.kind = height > 20   ? World::PropKind::Tower
                             : height > 11 ? World::PropKind::Block
                                           : World::PropKind::House;
                    p.halfExtents = {float(8.5 + Random(bx, bz, 8) * 1.5), float(height / 2),
                                     float(8.5 + Random(bx, bz, 9) * 1.5)};
                    p.position.y = float(l.TownLevel());
                    out.push_back(building);
                }
        }
    return out;
}
std::vector<Vec3> LampPositions(const Layout &l) {
    std::vector<Vec3> out;
    const auto nearJunction = [&](double v, bool alongX) {
        for (int k = 0; k < 4; ++k)
            if (std::abs(v - (alongX ? l.RoadX(k) : l.RoadZ(k))) < 10)
                return true;
        return false;
    };
    const float y = float(l.TownLevel());
    for (int k = 0; k < 4; ++k)
        for (double s = 16; s < 256; s += 32) {
            const double z = l.TownMinZ() + s, x = l.TownMinX() + s;
            for (double side : {-6.5, 6.5}) {
                if (!nearJunction(z, false))
                    out.push_back({float(l.RoadX(k) + side), y, float(z)});
                if (!nearJunction(x, true))
                    out.push_back({float(x), y, float(l.RoadZ(k) + side)});
            }
        }
    // Highway approaches on both sides of town.
    for (double d = 24; d <= 408; d += 48)
        for (double x : {l.TownMinX() - d, l.TownMinX() + 256 + d})
            if (x > 120 && x < l.SizeX() - 120)
                out.push_back(
                    {float(x), float(l.Height(x, l.HighwayZ() + 9)), float(l.HighwayZ() + 9)});
    std::sort(out.begin(), out.end(),
              [](Vec3 a, Vec3 b) { return a.z < b.z || (a.z == b.z && a.x < b.x); });
    out.erase(std::unique(out.begin(), out.end(),
                          [](Vec3 a, Vec3 b) { return a.x == b.x && a.z == b.z; }),
              out.end());
    return out;
}
} // namespace
std::vector<World::CellProp> Layout::Props(int cx, int cz) const {
    std::vector<World::CellProp> out;
    const double x0 = cx * kCellSize, z0 = cz * kCellSize;
    const auto inside = [&](double x, double z) {
        return x >= x0 && x < x0 + kCellSize && z >= z0 && z < z0 + kCellSize;
    };
    for (const auto &b : TownBuildings(*this))
        if (inside(b.x, b.z)) {
            auto p = b.prop;
            p.position = {float(b.x - x0), p.position.y, float(b.z - z0)};
            out.push_back(p);
        }
    for (const auto &lamp : LampPositions(*this))
        if (inside(lamp.x, lamp.z))
            out.push_back({World::PropKind::Lamp,
                           {float(lamp.x - x0), lamp.y, float(lamp.z - z0)},
                           0,
                           {.2f, 2.6f, .2f}});
    if (!InTown(x0 + 16, z0 + 16, 24))
        for (int k = 0; k < 2; ++k) {
            const int salt = 31 + k * 8;
            const double x = x0 + 4 + Random(cx, cz, salt) * 24,
                         z = z0 + 4 + Random(cx, cz, salt + 1) * 24;
            double half = 5;
            const double road = RoadDistance(x, z, &half);
            if (Random(cx, cz, salt + 2) < .45 || road < half + 8)
                continue;
            out.push_back({World::PropKind::Tree,
                           {float(x - x0), float(Height(x, z)), float(z - z0)},
                           float(Random(cx, cz, salt + 3) * kPi),
                           {1.6f, float(2.6 + 2 * Random(cx, cz, salt + 4)), 1.6f}});
        }
    return out;
}
std::vector<Lamp> Layout::Lamps(int cx, int cz) const {
    std::vector<Lamp> out;
    const double x0 = cx * kCellSize, z0 = cz * kCellSize;
    for (const auto &lamp : LampPositions(*this))
        if (lamp.x >= x0 && lamp.x < x0 + kCellSize && lamp.z >= z0 && lamp.z < z0 + kCellSize)
            out.push_back({{lamp.x, lamp.y + 5.35f, lamp.z}});
    return out;
}
std::vector<unsigned char> Layout::CookCell(int cx, int cz) const {
    if (cx < 0 || cz < 0 || cx >= m_Width || cz >= m_Depth)
        throw std::invalid_argument("cell outside the OpenWorld layout");
    World::TerrainTile t;
    t.samples = kSamples;
    t.spacing = 2;
    std::vector<World::Surface> surface;
    for (int j = 0; j < kSamples; ++j)
        for (int i = 0; i < kSamples; ++i) {
            const double x = cx * kCellSize + i * 2, z = cz * kCellSize + j * 2;
            t.heights.push_back(float(Height(x, z)));
            surface.push_back(SurfaceAt(x, z));
        }
    return World::CookCell(t, Props(cx, cz), surface);
}
void Layout::CookArchive(const std::filesystem::path &output) const {
    std::vector<std::string> names;
    for (int z = 0; z < m_Depth; ++z)
        for (int x = 0; x < m_Width; ++x)
            names.push_back(World::CellName({x, z}));
    Assets::PackedArchive::CookGenerated(output, std::move(names), [this](const std::string &n) {
        const auto slash = n.find('/'), under = n.find('_'), dot = n.find('.');
        return CookCell(std::stoi(n.substr(slash + 1, under - slash - 1)),
                        std::stoi(n.substr(under + 1, dot - under - 1)));
    });
}
Navigation::TileGeometry Layout::NavigationGeometry(int cx, int cz) const {
    Navigation::TileGeometry g;
    const double x0 = cx * kCellSize - 4, z0 = cz * kCellSize - 4;
    const int n = 21; // 2 m spacing over the cell plus a 4 m border
    for (int j = 0; j < n; ++j)
        for (int i = 0; i < n; ++i) {
            const double x = x0 + i * 2, z = z0 + j * 2;
            g.vertices.push_back({float(x), float(Height(x, z)), float(z)});
        }
    const auto area = [&](double x, double z) {
        switch (SurfaceAt(x, z)) {
        case World::Surface::Road:
            return kAreaRoad;
        case World::Surface::Sidewalk:
            return kAreaSidewalk;
        case World::Surface::Plaza:
            return kAreaPlaza;
        default:
            return kAreaGrass;
        }
    };
    for (int j = 0; j + 1 < n; ++j)
        for (int i = 0; i + 1 < n; ++i) {
            const auto a = std::uint32_t(j * n + i), b = a + std::uint32_t(n), c = b + 1, d = a + 1;
            g.indices.insert(g.indices.end(), {a, b, c, a, c, d});
            const auto tag = area(x0 + i * 2 + 1, z0 + j * 2 + 1);
            g.triangleAreas.insert(g.triangleAreas.end(), {tag, tag});
        }
    for (const auto &b : TownBuildings(*this)) {
        const auto &h = b.prop.halfExtents;
        if (b.x + h.x < x0 - 8 || b.x - h.x > x0 + 48 || b.z + h.z < z0 - 8 || b.z - h.z > z0 + 48)
            continue;
        const auto base = std::uint32_t(g.vertices.size());
        const float y0 = b.prop.position.y - 1, y1 = b.prop.position.y + h.y * 2;
        for (float y : {y0, y1})
            for (const auto &[dx, dz] : {std::pair{-1.0f, -1.0f}, std::pair{-1.0f, 1.0f},
                                         std::pair{1.0f, 1.0f}, std::pair{1.0f, -1.0f}})
                g.vertices.push_back({float(b.x) + dx * h.x, y, float(b.z) + dz * h.z});
        const std::uint32_t faces[][4] = {
            {4, 5, 6, 7}, {0, 4, 7, 3}, {3, 7, 6, 2}, {2, 6, 5, 1}, {1, 5, 4, 0}};
        for (const auto &f : faces) {
            g.indices.insert(g.indices.end(), {base + f[0], base + f[1], base + f[2], base + f[0],
                                               base + f[2], base + f[3]});
            g.triangleAreas.insert(g.triangleAreas.end(), {kAreaGrass, kAreaGrass});
        }
    }
    return g;
}
AI::TrafficNetwork Layout::Traffic() const {
    struct Node {
        Vec3 p;
        int id;
        float half;
    };
    std::vector<Node> nodes;
    for (int j = 0; j < 4; ++j)
        for (int i = 0; i < 4; ++i)
            nodes.push_back({{float(RoadX(i)), float(m_TownLevel), float(RoadZ(j))}, j * 4 + i, 8});
    const auto endNode = [&](double x, double z) {
        nodes.push_back({{float(x), float(Height(x, z)), float(z)}, int(nodes.size()), 0});
        return int(nodes.size() - 1);
    };
    const int west = endNode(96, HighwayZ()), east = endNode(SizeX() - 96, HighwayZ()),
              north = endNode(HighwayX(), 96), south = endNode(HighwayX(), SizeZ() - 96);
    std::vector<std::pair<int, int>> edges;
    for (int j = 0; j < 4; ++j)
        for (int i = 0; i < 4; ++i) {
            if (i + 1 < 4)
                edges.push_back({j * 4 + i, j * 4 + i + 1});
            if (j + 1 < 4)
                edges.push_back({j * 4 + i, (j + 1) * 4 + i});
        }
    edges.push_back({west, 1 * 4 + 0});
    edges.push_back({1 * 4 + 3, east});
    edges.push_back({north, 0 * 4 + 2});
    edges.push_back({3 * 4 + 2, south});
    AI::TrafficNetwork net;
    std::map<std::pair<int, int>, std::uint32_t> lanes;
    const auto addLane = [&](int a, int b) {
        const Vec3 pa = nodes[std::size_t(a)].p, pb = nodes[std::size_t(b)].p;
        const Vec3 d = Normalize(Vec3{pb.x - pa.x, 0, pb.z - pa.z});
        const bool highway = a >= 16 || b >= 16 || !InTown(pa.x, pa.z) || !InTown(pb.x, pb.z);
        const float offset = highway ? 3 : 2.5f;
        const Vec3 right{-d.z, 0, d.x};
        const Vec3 start = pa + d * nodes[std::size_t(a)].half + right * offset,
                   end = pb - d * nodes[std::size_t(b)].half + right * offset;
        AI::TrafficLane lane;
        const float length = Length(Vec3{end.x - start.x, 0, end.z - start.z});
        const int steps = std::max(1, int(length / 16));
        for (int s = 0; s <= steps; ++s) {
            const Vec3 p = start + (end - start) * (float(s) / float(steps));
            lane.points.push_back({p.x, float(Height(p.x, p.z)), p.z});
        }
        lane.speedLimit = highway ? 22.0f : 11.0f;
        lanes[{a, b}] = std::uint32_t(net.lanes.size());
        net.lanes.push_back(lane);
    };
    for (auto [a, b] : edges) {
        addLane(a, b);
        addLane(b, a);
    }
    std::map<int, std::vector<int>> neighbours;
    for (auto [a, b] : edges) {
        neighbours[a].push_back(b);
        neighbours[b].push_back(a);
    }
    for (const auto &node : nodes) {
        const auto &adjacent = neighbours[node.id];
        for (int from : adjacent)
            for (int to : adjacent) {
                if (from == to && adjacent.size() > 1)
                    continue; // U-turns only at dead ends
                const auto in = lanes[{from, node.id}], out = lanes[{node.id, to}];
                const Vec3 p0 = net.lanes[in].points.back(), p1 = net.lanes[out].points.front();
                const Vec3 din =
                    Normalize(p0 - net.lanes[in].points[net.lanes[in].points.size() - 2]);
                AI::TrafficLane c;
                if (from == to) { // turnaround loop around the end disc
                    const Vec3 side = p1 - p0;
                    c.points = decltype(c.points){p0, p0 + din * 10, p0 + din * 16 + side * .5f,
                                                  p1 + din * 10, p1};
                } else {
                    const Vec3 mid = (p0 + p1) * .5f;
                    c.points = decltype(c.points){p0, mid + (node.p - mid) * .35f, p1};
                }
                for (auto &p : c.points)
                    p.y = float(Height(p.x, p.z));
                const Vec3 dout =
                    Normalize(net.lanes[out].points[1] - net.lanes[out].points.front());
                c.speedLimit = Dot(Vec3{din.x, 0, din.z}, Vec3{dout.x, 0, dout.z}) > .9f ? 9 : 5.5f;
                c.next = decltype(c.next){out};
                c.intersection = node.id;
                net.lanes[in].next.push_back(std::uint32_t(net.lanes.size()));
                net.lanes.push_back(c);
            }
    }
    net.Validate();
    return net;
}
std::vector<Vec3> Layout::PedestrianPoints() const {
    std::vector<Vec3> out;
    const float y = float(m_TownLevel);
    for (int k = 0; k < 4; ++k)
        for (double s = 8; s < 256; s += 16)
            for (double side : {-6.5, 6.5}) {
                const double z = m_TownZ + s, x = m_TownX + s;
                bool nearX = false, nearZ = false;
                for (int q = 0; q < 4; ++q) {
                    nearX = nearX || std::abs(z - RoadZ(q)) < 9;
                    nearZ = nearZ || std::abs(x - RoadX(q)) < 9;
                }
                if (!nearX)
                    out.push_back({float(RoadX(k) + side), y, float(z)});
                if (!nearZ)
                    out.push_back({float(x), y, float(RoadZ(k) + side)});
            }
    return out;
}
Vec3 Layout::PlayerSpawn() const {
    return {float(RoadX(2) + 14), float(m_TownLevel + 1.2), float(HighwayZ() + 7)};
}
Vec3 Layout::VehicleSpawn() const {
    return {float(RoadX(2) + 22), float(m_TownLevel + 1.0), float(HighwayZ() + 3)};
}
std::vector<Vec3> Layout::DriveRoute() const {
    std::vector<Vec3> route;
    const auto at = [&](double x, double z) {
        route.push_back({float(x), float(Height(x, z)), float(z)});
    };
    // Drive on the right: eastbound uses z + 3, westbound z - 3. Each end has a
    // flattened turnaround disc; the route loops left around a 10 m circle.
    const double z = HighwayZ(), east = SizeX() - 96, west = 96;
    for (double x = RoadX(2) + 40; x < east - 26; x += 24)
        at(x, z + 3);
    at(east - 20, z + 6);
    for (int a = 0; a <= 8; ++a) {
        const double angle = kPi / 2 - kPi * a / 8;
        at(east - 6 + 10 * std::cos(angle), z + 10 * std::sin(angle));
    }
    at(east - 20, z - 6);
    for (double x = east - 30; x > west + 26; x -= 24)
        at(x, z - 3);
    at(west + 20, z - 6);
    for (int a = 0; a <= 8; ++a) {
        const double angle = -kPi / 2 - kPi * a / 8;
        at(west + 6 + 10 * std::cos(angle), z + 10 * std::sin(angle));
    }
    at(west + 20, z + 6);
    for (double x = west + 30; x < RoadX(2) + 14; x += 24)
        at(x, z + 3);
    // Pull over onto the kerb so traffic can pass the parked car.
    at(RoadX(2) + 26, z + 5);
    at(RoadX(2) + 36, z + 6.5);
    return route;
}
std::vector<Vec3> Layout::WalkRoute() const {
    std::vector<Vec3> route;
    const auto at = [&](double x, double z) {
        route.push_back({float(x), float(Height(x, z)), float(z)});
    };
    const double shoulder = HighwayX() + 9.5;
    at(RoadX(2) + 14, HighwayZ() + 8);
    at(shoulder, HighwayZ() + 9);
    for (double z = HighwayZ() + 30; z < SizeZ() - 140; z += 32)
        at(shoulder, z);
    for (double z = SizeZ() - 140; z > HighwayZ() + 30; z -= 32)
        at(shoulder, z);
    at(shoulder, HighwayZ() + 8);
    at(RoadX(2) + 18, HighwayZ() + 8);
    return route;
}
} // namespace OpenWorld
