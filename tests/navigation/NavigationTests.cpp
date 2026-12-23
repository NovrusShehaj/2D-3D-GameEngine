// P23 navigation: Recast tile builds, Detour path correctness (straight, around
// obstacles, unreachable, area costs/exclusion, streamed tiles), raycasts,
// deterministic random points, malformed input, concurrent builds and the LOD
// crowd. `--baseline` prints the N-agent performance table (Release evidence).
#include "Engine/Jobs/JobSystem.hpp"
#include "Engine/Navigation/Crowd.hpp"
#include "Engine/Navigation/TileStreamer.hpp"
#include <algorithm>
#include <chrono>
#include <cmath>
#include <cstring>
#include <future>
#include <iomanip>
#include <iostream>
#include <map>
#include <thread>
using namespace Engine;
using namespace Engine::Navigation;
namespace {
int failures = 0;
#define CHECK(x)                                                                                   \
    do {                                                                                           \
        if (!(x)) {                                                                                \
            ++failures;                                                                            \
            std::cerr << __LINE__ << ": " #x "\n";                                                 \
        }                                                                                          \
    } while (false)
struct Box {
    float x0, z0, x1, z1, height;
};
void Quad(TileGeometry &g, float x0, float z0, float x1, float z1, float y) {
    const auto base = static_cast<std::uint32_t>(g.vertices.size());
    g.vertices.insert(g.vertices.end(), {{x0, y, z0}, {x0, y, z1}, {x1, y, z1}, {x1, y, z0}});
    g.indices.insert(g.indices.end(), {base, base + 1, base + 2, base, base + 2, base + 3});
}
void Solid(TileGeometry &g, const Box &b) {
    const auto base = static_cast<std::uint32_t>(g.vertices.size());
    for (float y : {0.0f, b.height})
        g.vertices.insert(g.vertices.end(),
                          {{b.x0, y, b.z0}, {b.x0, y, b.z1}, {b.x1, y, b.z1}, {b.x1, y, b.z0}});
    const std::uint32_t faces[][4] = {
        {4, 5, 6, 7}, {0, 4, 7, 3}, {3, 7, 6, 2}, {2, 6, 5, 1}, {1, 5, 4, 0}};
    for (const auto &f : faces)
        g.indices.insert(g.indices.end(), {base + f[0], base + f[1], base + f[2], base + f[0],
                                           base + f[2], base + f[3]});
}
TileGeometry Ground(float x0, float z0, float x1, float z1, const std::vector<Box> &boxes = {}) {
    TileGeometry g;
    for (float x = x0; x < x1; x += 4)
        for (float z = z0; z < z1; z += 4)
            Quad(g, x, z, std::min(x + 4, x1), std::min(z + 4, z1), 0);
    for (const auto &b : boxes)
        Solid(g, b);
    return g;
}
std::shared_ptr<const NavTile> Build(const NavMeshConfig &c, TileKey key, const TileGeometry &g) {
    auto r = BuildTile(c, key, g);
    if (!r.error.empty())
        std::cerr << "build error: " << r.error << '\n';
    CHECK(r.error.empty() && r.tile);
    return r.tile;
}
bool SegmentHitsRect(Vec3 a, Vec3 b, const Box &r, float shrink) {
    const float x0 = r.x0 + shrink, x1 = r.x1 - shrink, z0 = r.z0 + shrink, z1 = r.z1 - shrink;
    for (int i = 0; i <= 64; ++i) {
        const float t = float(i) / 64;
        const float x = a.x + (b.x - a.x) * t, z = a.z + (b.z - a.z) * t;
        if (x > x0 && x < x1 && z > z0 && z < z1)
            return true;
    }
    return false;
}
bool PathHits(const Path &p, const Box &r, float shrink) {
    for (std::size_t i = 1; i < p.points.size(); ++i)
        if (SegmentHitsRect(p.points[i - 1], p.points[i], r, shrink))
            return true;
    return false;
}
void Straight() {
    NavMeshConfig c;
    NavMesh nav(c);
    CHECK(nav.AddTile(Build(c, {0, 0}, Ground(-4, -4, 36, 36))));
    CHECK(nav.GetTileCount() == 1 && nav.GetPolygonCount() > 0 && nav.GetTileBytes() > 0);
    const auto p = nav.FindPath({2, 0, 2}, {30, 0, 30});
    std::cout << "straight points=" << p.points.size() << " length=" << p.length << '\n';
    CHECK(p.status == PathStatus::Complete && p.points.size() == 2);
    CHECK(std::abs(p.length - std::sqrt(2.0f) * 28) < .05f);
    CHECK(std::abs(p.points.back().x - 30) < .01f && std::abs(p.points.back().y) < .25f);
    const auto n = nav.FindNearest({10, 3, 10}, {1, 4, 1});
    CHECK(n.found && std::abs(n.position.y) < .25f && n.area == kGroundArea);
    CHECK(!nav.FindNearest({100, 0, 100}).found);
    CHECK(nav.FindPath({100, 0, 100}, {2, 0, 2}).status == PathStatus::NoPath);
    CHECK(nav.FindPath({std::nanf(""), 0, 0}, {2, 0, 2}).status == PathStatus::Invalid);
    CHECK(!nav.Raycast({2, 0, 16}, {30, 0, 16}).blocked);
}
void Detour() {
    NavMeshConfig c;
    NavMesh nav(c);
    const Box wall{10, -4, 11, 24, 2};
    CHECK(nav.AddTile(Build(c, {0, 0}, Ground(-4, -4, 36, 36, {wall}))));
    const auto p = nav.FindPath({5, 0, 5}, {16, 0, 5});
    const float r = c.agentRadius;
    const float expected =
        std::hypot(10 - r - 5, 24 + r - 5) + (1 + 2 * r) + std::hypot(16 - (11 + r), 24 + r - 5);
    std::cout << "detour points=" << p.points.size() << " length=" << p.length
              << " analytic=" << expected << '\n';
    CHECK(p.status == PathStatus::Complete && p.points.size() >= 3);
    CHECK(std::abs(p.length - expected) / expected < .06f);
    CHECK(!PathHits(p, wall, -r * .5f));
    const auto ray = nav.Raycast({5, 0, 5}, {16, 0, 5});
    CHECK(ray.blocked && ray.fraction > .3f && ray.fraction < .55f && ray.normal.x < -.9f);
    // A closed room: the target is unreachable from outside.
    NavMesh room(c);
    const std::vector<Box> walls{
        {14, 14, 22, 15, 3}, {14, 21, 22, 22, 3}, {14, 14, 15, 22, 3}, {21, 14, 22, 22, 3}};
    CHECK(room.AddTile(Build(c, {0, 0}, Ground(-4, -4, 36, 36, walls))));
    const auto blocked = room.FindPath({3, 0, 3}, {18, 0, 18});
    std::cout << "closed room status=" << int(blocked.status) << '\n';
    CHECK(blocked.status == PathStatus::Partial || blocked.status == PathStatus::NoPath);
    if (!blocked.points.empty()) {
        const auto e = blocked.points.back();
        CHECK(std::max(std::abs(e.x - 18), std::abs(e.z - 18)) > 3.5f); // stays outside
    }
}
void Areas() {
    NavMeshConfig c;
    NavMesh nav(c);
    auto g = Ground(-4, -4, 36, 36);
    AreaVolume road;
    road.polygon = decltype(road.polygon){{10, 8}, {10, 24}, {22, 24}, {22, 8}};
    road.area = 3;
    g.areaVolumes.push_back(road);
    CHECK(nav.AddTile(Build(c, {0, 0}, g)));
    QueryFilter cheap, expensive, excluded;
    expensive.areaCost[3] = 10;
    excluded.excludedAreas = 1u << 3;
    const auto direct = nav.FindPath({16, 0, 2}, {16, 0, 30}, cheap);
    const auto around = nav.FindPath({16, 0, 2}, {16, 0, 30}, expensive);
    const auto avoid = nav.FindPath({16, 0, 2}, {16, 0, 30}, excluded);
    const Box roadBox{10, 8, 22, 24, 0};
    std::cout << "areas direct=" << direct.length << " costly=" << around.length
              << " excluded=" << avoid.length << '\n';
    CHECK(direct.status == PathStatus::Complete && direct.length < 28.5f);
    CHECK(std::find(direct.areas.begin(), direct.areas.end(), 3) != direct.areas.end());
    CHECK(around.status == PathStatus::Complete && around.length > 30 &&
          !PathHits(around, roadBox, .3f));
    CHECK(avoid.status == PathStatus::Complete && !PathHits(avoid, roadBox, .3f));
    CHECK(nav.FindNearest({16, 0, 16}).area == 3);
    bool threw = false;
    QueryFilter bad;
    bad.excludedAreas = 1ull << 40;
    try {
        nav.FindPath({16, 0, 2}, {16, 0, 30}, bad);
    } catch (const std::invalid_argument &) {
        threw = true;
    }
    CHECK(threw);
}
void Streaming() {
    NavMeshConfig c;
    NavMesh nav(c);
    const auto world = Ground(-4, -4, 100, 36);
    std::vector<std::shared_ptr<const NavTile>> tiles;
    for (int x = 0; x < 3; ++x)
        tiles.push_back(Build(c, {x, 0}, world));
    for (auto &t : tiles)
        CHECK(nav.AddTile(t));
    const auto g0 = nav.GetGeneration();
    const auto full = nav.FindPath({5, 0, 16}, {90, 0, 16});
    CHECK(full.status == PathStatus::Complete && std::abs(full.length - 85) < .2f);
    CHECK(nav.TileAt({40, 0, 3}) == (TileKey{1, 0}));
    CHECK(nav.RemoveTile({1, 0}) && !nav.RemoveTile({1, 0}) && nav.GetGeneration() > g0);
    const auto cut = nav.FindPath({5, 0, 16}, {90, 0, 16});
    std::cout << "streamed tiles cut status=" << int(cut.status)
              << " end x=" << (cut.points.empty() ? -1.0f : cut.points.back().x) << '\n';
    CHECK(cut.status == PathStatus::Partial && !cut.points.empty() && cut.points.back().x < 32.5f);
    // Target inside an unloaded tile: plan to the closest resident polygon.
    const auto towards = nav.FindPath({5, 0, 16}, {45, 0, 16});
    CHECK(towards.status == PathStatus::Partial && towards.points.back().x > 30);
    CHECK(nav.AddTile(tiles[1]));
    CHECK(nav.FindPath({5, 0, 16}, {90, 0, 16}).status == PathStatus::Complete);
    // Re-adding a tile replaces it; immutable tiles can be shared by meshes.
    NavMesh other(c);
    CHECK(other.AddTile(tiles[1]) && nav.AddTile(tiles[1]) && nav.GetTileCount() == 3);
    NavMeshConfig wider = c;
    wider.agentRadius = .6f;
    NavMesh mismatched(wider);
    CHECK(!mismatched.AddTile(tiles[0]));
    std::uint32_t a = 7, b = 7;
    const auto ra = nav.RandomPoint(a), rb = nav.RandomPoint(b);
    CHECK(ra.found && rb.found && ra.position.x == rb.position.x && ra.position.z == rb.position.z);
    CHECK(a == b && a != 7 && nav.FindNearest(ra.position, {.1f, .5f, .1f}).found);
    CHECK(!nav.DebugDraw().empty());
}
void Malformed() {
    NavMeshConfig c;
    auto g = Ground(0, 0, 32, 32);
    auto bad = g;
    bad.vertices[3].y = std::nanf("");
    CHECK(!BuildTile(c, {0, 0}, bad).error.empty());
    bad = g;
    bad.indices.back() = 999999;
    CHECK(!BuildTile(c, {0, 0}, bad).error.empty());
    bad = g;
    bad.indices.pop_back();
    CHECK(!BuildTile(c, {0, 0}, bad).error.empty());
    bad = g;
    bad.triangleAreas = {1, 2};
    CHECK(!BuildTile(c, {0, 0}, bad).error.empty());
    bad = g;
    bad.triangleAreas.assign(g.indices.size() / 3, 63);
    CHECK(!BuildTile(c, {0, 0}, bad).error.empty());
    bad = g;
    bad.areaVolumes.push_back({{{0, 0}, {1, 1}}, 0, 1, 2});
    CHECK(!BuildTile(c, {0, 0}, bad).error.empty());
    const auto empty = BuildTile(c, {0, 0}, {});
    CHECK(empty.empty && !empty.tile && empty.error.empty());
    // Geometry entirely outside the tile produces no walkable surface.
    const auto outside = BuildTile(c, {5, 5}, g);
    CHECK(outside.empty && !outside.tile);
    auto steep = TileGeometry{};
    steep.vertices = decltype(steep.vertices){{0, 0, 0}, {0, 30, 32}, {32, 30, 32}, {32, 0, 0}};
    steep.indices = decltype(steep.indices){0, 1, 2, 0, 2, 3};
    CHECK(BuildTile(c, {0, 0}, steep).empty);
    NavMeshConfig invalid = c;
    invalid.cellSize = .3f; // 32 / 0.3 is not an integer cell count
    bool threw = false;
    try {
        NavMesh nav(invalid);
    } catch (const std::invalid_argument &) {
        threw = true;
    }
    CHECK(threw && !BuildTile(invalid, {0, 0}, g).error.empty());
}
void Concurrent() {
    NavMeshConfig c;
    const auto world = Ground(-4, -4, 100, 100, {{20, 20, 26, 60, 3}, {50, 10, 80, 14, 2}});
    std::map<TileKey, std::shared_ptr<const NavTile>> serial, parallel;
    for (int z = 0; z < 3; ++z)
        for (int x = 0; x < 3; ++x)
            serial[{x, z}] = Build(c, {x, z}, world);
    Jobs::JobSystem jobs(4);
    std::map<TileKey, std::shared_future<void>> futures;
    std::map<TileKey, BuildResult> results;
    for (const auto &[key, tile] : serial) {
        (void)tile;
        results[key];
    }
    for (auto &[key, result] : results) {
        auto *out = &result;
        const auto k = key;
        futures[key] = jobs.Submit([&c, &world, out, k] { *out = BuildTile(c, k, world); });
    }
    for (auto &[key, future] : futures) {
        (void)key;
        future.get();
    }
    jobs.Shutdown();
    NavMesh nav(c);
    double total = 0;
    for (auto &[key, result] : results) {
        CHECK(result.tile && result.error.empty());
        total += result.milliseconds;
        CHECK(result.tile->GetBytes() == serial[key]->GetBytes());
        CHECK(nav.AddTile(result.tile));
    }
    std::cout << "concurrent 3x3 tiles bytes=" << nav.GetTileBytes()
              << " polys=" << nav.GetPolygonCount() << " build ms total=" << total << '\n';
    const auto p = nav.FindPath({4, 0, 90}, {90, 0, 4});
    CHECK(p.status == PathStatus::Complete && p.length > 120);
}
// Streamed cells: tiles are built on workers and follow cell residency.
void TileStreaming() {
    NavMeshConfig c;
    NavMesh nav(c);
    Jobs::JobSystem jobs(2);
    NavTileStreamer streamer(nav, jobs, 4);
    auto world = std::make_shared<const TileGeometry>(Ground(-4, -4, 100, 36));
    for (int x = 0; x < 3; ++x)
        CHECK(streamer.Request({x, 0}, world));
    // Cancel before publication: the build finishes on a worker but is never added.
    CHECK(streamer.Remove({2, 0}) && !streamer.IsPending({2, 0}));
    for (int i = 0; i < 2000 && streamer.GetTelemetry().added < 2; ++i) {
        streamer.Pump(1);
        std::this_thread::sleep_for(std::chrono::milliseconds(1));
    }
    const auto t = streamer.GetTelemetry();
    std::cout << "tile streaming added=" << t.added << " cancelled=" << t.cancelled
              << " max build ms=" << t.maxBuildMilliseconds << '\n';
    CHECK(t.added == 2 && t.cancelled == 1 && nav.GetTileCount() == 2 && !nav.HasTile({2, 0}));
    CHECK(nav.FindPath({5, 0, 16}, {60, 0, 16}).status == PathStatus::Complete);
    CHECK(streamer.Request({2, 0}, world));
    for (int i = 0; i < 2000 && !nav.HasTile({2, 0}); ++i) {
        streamer.Pump();
        std::this_thread::sleep_for(std::chrono::milliseconds(1));
    }
    CHECK(nav.FindPath({5, 0, 16}, {90, 0, 16}).status == PathStatus::Complete);
    CHECK(streamer.Remove({1, 0}) && streamer.GetTelemetry().removed == 1);
    CHECK(nav.FindPath({5, 0, 16}, {90, 0, 16}).status == PathStatus::Partial);
    // Queue limit and empty cells.
    for (int x = 10; x < 14; ++x)
        CHECK(streamer.Request({x, 0}, std::make_shared<const TileGeometry>()));
    CHECK(!streamer.Request({20, 0}, world) && streamer.GetTelemetry().rejected == 1);
    for (int i = 0; i < 2000 && streamer.GetTelemetry().pending; ++i) {
        streamer.Pump(8);
        std::this_thread::sleep_for(std::chrono::milliseconds(1));
    }
    CHECK(streamer.GetTelemetry().empty == 4 && streamer.GetTelemetry().failed == 0);
    jobs.Shutdown();
}
// AUD-01 regression: cancelled builds stay counted until their jobs finish, so
// request/remove churn cannot queue unbounded work or retain geometry.
void CancellationChurn() {
    Jobs::JobSystem jobs(1, 128);
    NavMesh nav;
    NavTileStreamer streamer(nav, jobs, 1);
    std::promise<void> entered, release;
    auto started = entered.get_future();
    auto gate = release.get_future().share();
    auto blocker = jobs.Submit([&entered, gate] {
        entered.set_value();
        gate.wait();
    });
    started.wait();
    auto geometry = std::make_shared<const TileGeometry>(Ground(-4, -4, 36, 36));
    int accepted = 0;
    for (int i = 0; i < 32; ++i) {
        accepted += streamer.Request({i, 0}, geometry) ? 1 : 0;
        streamer.Remove({i, 0});
    }
    const auto queued = jobs.GetStatistics().queued;
    const auto t = streamer.GetTelemetry();
    std::cout << "cancellation churn accepted=" << accepted << " queued=" << queued
              << " in_flight=" << streamer.InFlight() << " retired=" << t.retired
              << " rejected=" << t.rejected << " geometry_owners=" << geometry.use_count() << '\n';
    CHECK(accepted == 1 && queued == 1 && streamer.InFlight() == 1 && t.retired == 1);
    CHECK(t.rejected == 31 && geometry.use_count() == 1); // the cancelled build dropped its input
    release.set_value();
    blocker.get();
    jobs.WaitIdle();
    streamer.Pump();
    CHECK(streamer.InFlight() == 0 && streamer.GetTelemetry().skipped == 1 &&
          nav.GetTileCount() == 0);
    CHECK(streamer.Request({0, 0}, geometry)); // capacity returns once the build is reaped
    jobs.WaitIdle();
    streamer.Pump();
    CHECK(nav.GetTileCount() == 1 && streamer.InFlight() == 0);
    jobs.Shutdown();
}
// Crowd: avoidance, arrivals, LOD transitions and streamed-tile freezing.
void CrowdBehaviour() {
    NavMeshConfig c;
    NavMesh nav(c);
    const auto world = Ground(-4, -4, 100, 36, {{40, 6, 44, 26, 2}});
    for (int x = 0; x < 3; ++x)
        CHECK(nav.AddTile(Build(c, {x, 0}, world)));
    Crowd crowd(nav, 64, {30, 200, 4, 32, .6f});
    crowd.SetFocus({16, 0, 16});
    std::vector<AgentId> ids;
    for (int i = 0; i < 16; ++i) {
        const float z = 4 + float(i % 8) * 3.5f;
        const bool left = i < 8;
        auto id = crowd.Add({left ? 4.0f : 28.0f, 0, z});
        CHECK(id != 0);
        CHECK(crowd.SetTarget(id, {left ? 28.0f : 4.0f, 0, 31 - z + 4}));
        ids.push_back(id);
    }
    CHECK(crowd.Add({500, 0, 500}) == 0);
    float minSeparation = 1e9f;
    std::size_t arrived = 0;
    for (int step = 0; step < 60 * 40 && arrived < ids.size(); ++step) {
        crowd.Update(1.0f / 60);
        arrived = 0;
        for (std::size_t i = 0; i < ids.size(); ++i) {
            const auto a = crowd.Get(ids[i]);
            CHECK(IsFinite(a.position));
            arrived += a.motion == AgentMotion::Arrived ? 1 : 0;
            for (std::size_t j = i + 1; j < ids.size(); ++j) {
                const auto b = crowd.Get(ids[j]).position;
                minSeparation =
                    std::min(minSeparation, std::hypot(a.position.x - b.x, a.position.z - b.z));
            }
        }
    }
    const auto stats = crowd.GetStatistics();
    std::cout << "crowd 16 crossing: arrived=" << arrived << " min separation=" << minSeparation
              << " near=" << stats.nearAgents << '\n';
    CHECK(arrived == ids.size());
    CHECK(minSeparation > .35f); // radii .35 each: overlap bounded by local avoidance
    // LOD: an agent walking past the wall towards the far tile with the focus left behind.
    auto walker = crowd.Add({6, 0, 30});
    CHECK(crowd.SetTarget(walker, {90, 0, 30}));
    bool sawNear = false, sawFar = false, sawFrozen = false, resumed = false;
    for (int step = 0; step < 60 * 90; ++step) {
        const auto s = crowd.Get(walker);
        sawNear = sawNear || s.lod == AgentLod::Near;
        sawFar = sawFar || s.lod == AgentLod::Far;
        if (step == 60 * 30) {
            CHECK(nav.RemoveTile({2, 0}));
            crowd.SetFocus({400, 0, 30}); // beyond farRadius: the walker freezes
        }
        if (step == 60 * 32) {
            sawFrozen = crowd.Get(walker).lod == AgentLod::Frozen;
            crowd.SetFocus({16, 0, 16});
        }
        if (step == 60 * 40)
            CHECK(nav.AddTile(Build(c, {2, 0}, world)));
        crowd.Update(1.0f / 60);
        if (step > 60 * 40 && crowd.Get(walker).motion == AgentMotion::Arrived) {
            resumed = true;
            break;
        }
    }
    const auto end = crowd.Get(walker);
    const auto s = crowd.GetStatistics();
    std::cout << "crowd LOD walker x=" << end.position.x << " near=" << sawNear << " far=" << sawFar
              << " frozen=" << sawFrozen << " promotions=" << s.promotions
              << " demotions=" << s.demotions << " repaths=" << s.repaths << '\n';
    CHECK(sawNear && sawFar && sawFrozen && resumed && end.position.x > 88);
    CHECK(crowd.Remove(walker) && !crowd.Remove(walker) && crowd.GetCount() == ids.size());
    bool threw = false;
    try {
        (void)crowd.Get(walker);
    } catch (const std::invalid_argument &) {
        threw = true;
    }
    CHECK(threw);
}
struct Baseline {
    double mean = 0, p99 = 0;
    std::size_t near = 0, far = 0;
};
Baseline RunAgents(NavMesh &nav, std::size_t count, std::size_t maxNear, float nearRadius,
                   int steps) {
    Crowd crowd(nav, count, {nearRadius, 1000, 4, maxNear, .6f});
    crowd.SetFocus({64, 0, 64});
    std::uint32_t seed = 12345;
    std::vector<AgentId> ids;
    while (ids.size() < count) {
        auto p = nav.RandomPoint(seed);
        if (!p.found)
            continue;
        auto id = crowd.Add(p.position);
        if (!id)
            continue;
        crowd.SetTarget(id, nav.RandomPoint(seed).position);
        ids.push_back(id);
    }
    std::vector<double> times;
    for (int step = 0; step < steps; ++step) {
        const auto s = crowd.Update(1.0f / 30);
        times.push_back(s.milliseconds);
        for (auto id : ids)
            if (crowd.Get(id).motion != AgentMotion::Moving)
                crowd.SetTarget(id, nav.RandomPoint(seed).position);
    }
    for (auto id : ids)
        CHECK(IsFinite(crowd.Get(id).position));
    Baseline b;
    for (double t : times)
        b.mean += t;
    b.mean /= double(times.size());
    std::sort(times.begin(), times.end());
    b.p99 = times[std::min(times.size() - 1, times.size() * 99 / 100)];
    b.near = crowd.GetStatistics().nearAgents;
    b.far = crowd.GetStatistics().farAgents;
    return b;
}
void AgentBaseline(bool full) {
    NavMeshConfig c;
    NavMesh nav(c);
    std::vector<Box> blocks;
    for (float bx = 0; bx < 4; ++bx)
        for (float bz = 0; bz < 4; ++bz)
            blocks.push_back({8 + bx * 32, 8 + bz * 32, 22 + bx * 32, 20 + bz * 32, 6});
    const auto world = Ground(-4, -4, 132, 132, blocks);
    for (int z = 0; z < 4; ++z)
        for (int x = 0; x < 4; ++x)
            CHECK(nav.AddTile(Build(c, {x, z}, world)));
    const std::vector<std::size_t> counts =
        full ? std::vector<std::size_t>{100, 250, 500, 1000} : std::vector<std::size_t>{100};
    const int steps = full ? 900 : 90;
    std::cout << "N-agent baseline (" << steps << " updates at 30 Hz, 128x128 m, 16 blocks)\n";
    for (auto n : counts) {
        const auto all = RunAgents(nav, n, n, 1000, steps);
        const auto lod = RunAgents(nav, n, 128, 40, steps);
        std::cout << std::fixed << std::setprecision(3) << "agents=" << n
                  << " all-near mean_ms=" << all.mean << " p99_ms=" << all.p99
                  << " | LOD(<=128 near, 40 m) mean_ms=" << lod.mean << " p99_ms=" << lod.p99
                  << " near=" << lod.near << " far=" << lod.far << '\n'
                  << std::defaultfloat;
        CHECK(all.near == n && lod.near <= 128 && lod.near + lod.far == n);
    }
}
} // namespace
int main(int argc, char **argv) {
    const bool baseline = argc == 2 && std::strcmp(argv[1], "--baseline") == 0;
    try {
        if (!baseline) {
            Straight();
            Detour();
            Areas();
            Streaming();
            Malformed();
            Concurrent();
            TileStreaming();
            CancellationChurn();
            CrowdBehaviour();
        }
        AgentBaseline(baseline);
    } catch (const std::exception &e) {
        std::cerr << "navigation exception: " << e.what() << '\n';
        ++failures;
    }
    std::cout << "navigation failures=" << failures << '\n';
    return failures ? 1 : 0;
}
