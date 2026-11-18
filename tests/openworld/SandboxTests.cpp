// P25 OpenWorld headless acceptance: layout continuity/roads/traffic network,
// cooked v2 cells, an autopilot traversal on foot and by vehicle across the
// streamed map (memory ceiling, rebasing, LOD transitions, zero leaks),
// bit-identical determinism, an asynchronous-streaming run and an optional
// multi-lap soak (`--soak-minutes M [--size W H]`) with per-lap counters.
#include "SandboxGame.hpp"
#include <chrono>
#include <cmath>
#include <cstring>
#include <filesystem>
#include <iostream>
using namespace Engine;
using namespace OpenWorld;
namespace {
int failures = 0;
#define CHECK(x)                                                                                   \
    do {                                                                                           \
        if (!(x)) {                                                                                \
            ++failures;                                                                            \
            std::cerr << __LINE__ << ": " #x "\n";                                                 \
        }                                                                                          \
    } while (false)
void LayoutChecks(const Layout &l) {
    // Neighbouring cells share edge samples exactly (no cracks or steps).
    for (int cx = 5; cx < 9; ++cx) {
        const auto a = World::DecodeCell(l.CookCell(cx, 14)),
                   b = World::DecodeCell(l.CookCell(cx + 1, 14));
        for (int j = 0; j < kSamples; ++j)
            CHECK(a->terrain.heights[std::size_t(j * kSamples + kSamples - 1)] ==
                  b->terrain.heights[std::size_t(j * kSamples)]);
        CHECK(a->version == 2 && a->surface.size() == std::size_t(kSamples * kSamples));
    }
    // Roads are drivable: highway grade < 4 %, the town is flat.
    float worst = 0;
    for (double x = 100; x < l.SizeX() - 100; x += 4)
        worst = std::max(
            worst, float(std::abs(l.Height(x + 4, l.HighwayZ()) - l.Height(x, l.HighwayZ())) / 4));
    for (double z = 100; z < l.SizeZ() - 100; z += 4)
        worst = std::max(
            worst, float(std::abs(l.Height(l.HighwayX(), z + 4) - l.Height(l.HighwayX(), z)) / 4));
    std::cout << "layout " << l.Width() << 'x' << l.Depth() << " town level=" << l.TownLevel()
              << " worst highway grade=" << worst * 100 << "%\n";
    CHECK(worst < .04f);
    CHECK(std::abs(l.Height(l.TownMinX() + 10, l.TownMinZ() + 200) - l.TownLevel()) < 1e-6);
    CHECK(l.SurfaceAt(l.RoadX(0), l.TownMinZ() + 128) == World::Surface::Road);
    CHECK(l.SurfaceAt(l.RoadX(0) + 6.5, l.TownMinZ() + 128) == World::Surface::Sidewalk);
    std::size_t buildings = 0, lamps = 0, trees = 0;
    for (int z = 0; z < l.Depth(); ++z)
        for (int x = 0; x < l.Width(); ++x)
            for (const auto &p : l.Props(x, z))
                (p.kind == World::PropKind::Lamp   ? lamps
                 : p.kind == World::PropKind::Tree ? trees
                                                   : buildings)++;
    std::cout << "props buildings=" << buildings << " lamps=" << lamps << " trees=" << trees
              << '\n';
    CHECK(buildings == 32 && lamps > 120 && trees > 50);
    const auto net = l.Traffic();
    std::size_t connectors = 0;
    for (const auto &lane : net.lanes)
        connectors += lane.intersection >= 0 ? 1 : 0;
    std::cout << "traffic lanes=" << net.lanes.size() << " connectors=" << connectors << '\n';
    CHECK(connectors > 50 && net.lanes.size() > connectors + 40);
    const auto route = l.DriveRoute();
    for (std::size_t i = 0; i + 1 < route.size(); ++i) // the last point parks on the kerb
        CHECK(l.SurfaceAt(route[i].x, route[i].z) == World::Surface::Road);
    CHECK(l.SurfaceAt(route.back().x, route.back().z) == World::Surface::Sidewalk);
    const auto geometry =
        l.NavigationGeometry(int(l.TownMinX() / 32) + 1, int(l.TownMinZ() / 32) + 1);
    const auto tile = Navigation::BuildTile(
        {}, {int(l.TownMinX() / 32) + 1, int(l.TownMinZ() / 32) + 1}, geometry);
    CHECK(tile.tile && tile.error.empty());
}
struct RunResult {
    SandboxTelemetry telemetry;
    std::uint64_t hash = 0;
    bool clean = false, sawNearCar = false, sawFarCar = false, sawFrozen = false,
         sawNearPed = false;
    std::size_t maxBodies = 0;
};
RunResult Run(const std::filesystem::path &archive, int size, bool deterministic, int maxTicks,
              int laps, int pedestrians, int cars, int enters = 0) {
    SandboxOptions o;
    o.archive = archive;
    o.widthCells = o.depthCells = size;
    o.deterministic = deterministic;
    o.pedestrians = pedestrians;
    o.cars = cars;
    o.dayMinutes = 6; // exercise the weather/time cycle during the run
    SandboxGame game(o);
    game.SetAutopilot(true);
    RunResult r;
    // After a lap the autopilot walks back to the parked car: requiring a second
    // entry proves the car stayed on resident ground while the player was away.
    for (int t = 0; t < maxTicks && (game.GetTelemetry().laps < std::uint64_t(laps) ||
                                     game.GetTelemetry().enters < std::uint64_t(enters));
         ++t) {
        game.Step({});
        const auto &s = game.GetTelemetry();
        r.sawNearCar = r.sawNearCar || s.traffic.nearCars > 0;
        r.sawFarCar = r.sawFarCar || s.traffic.farCars > 0;
        r.sawFrozen = r.sawFrozen || s.crowd.frozenAgents > 0;
        r.sawNearPed = r.sawNearPed || s.crowd.nearAgents > 0;
        r.maxBodies = std::max(r.maxBodies, s.bodies);
        if (s.unaccountedBodies != 0) {
            std::cerr << "orphaned physics bodies: " << s.unaccountedBodies << '\n';
            CHECK(s.unaccountedBodies == 0);
            break;
        }
        if (s.streamBytes > 128u * 1024u * 1024u) {
            CHECK(false);
            break;
        }
    }
    r.telemetry = game.GetTelemetry();
    r.hash = game.Hash();
    r.clean = game.Shutdown();
    return r;
}
std::filesystem::path Cook(const Layout &layout, const std::filesystem::path &dir) {
    const auto path = dir / ("openworld-" + std::to_string(layout.Width()) + ".pack");
    if (!std::filesystem::exists(path))
        layout.CookArchive(path);
    return path;
}
} // namespace
int main(int argc, char **argv) {
    double soakMinutes = 0;
    int size = 32;
    for (int i = 1; i < argc; ++i) {
        if (!std::strcmp(argv[i], "--soak-minutes") && i + 1 < argc)
            soakMinutes = std::stod(argv[++i]);
        else if (!std::strcmp(argv[i], "--size") && i + 1 < argc)
            size = std::stoi(argv[++i]);
        else {
            std::cerr << "SandboxTests [--soak-minutes M] [--size CELLS]\n";
            return 2;
        }
    }
    const auto dir = std::filesystem::temp_directory_path() /
                     ("openworld-" +
                      std::to_string(std::chrono::steady_clock::now().time_since_epoch().count()));
    try {
        std::filesystem::create_directories(dir);
        const Layout layout(size, size);
        const auto archive = Cook(layout, dir);
        if (soakMinutes <= 0) {
            LayoutChecks(layout);
            const auto start = std::chrono::steady_clock::now();
            const auto r = Run(archive, size, true, 60 * 60 * 20, 1, 24, 12, 2);
            const double seconds =
                std::chrono::duration<double>(std::chrono::steady_clock::now() - start).count();
            const auto &t = r.telemetry;
            std::cout << "traversal ticks=" << t.ticks << " laps=" << t.laps
                      << " walked=" << t.walked << " m driven=" << t.driven
                      << " m enters=" << t.enters << " exits=" << t.exits
                      << " loads=" << t.streaming.loads << " unloads=" << t.streaming.unloads
                      << " rebases=" << t.streaming.rebases << " peak_bytes=" << t.peakBytes
                      << " peak_stream_ms=" << t.peakStreamMilliseconds
                      << " nav_tile_bytes=" << t.navTileBytes
                      << " nav_rejected=" << t.navigation.rejected
                      << " nav_tiles_added=" << t.navigation.added << " max_bodies=" << r.maxBodies
                      << " junction_entries=" << t.traffic.intersectionEntries
                      << " ped_arrivals=" << t.crowd.arrivals << " recoveries=" << t.recoveries
                      << " hours=" << t.hours << " wall_s=" << seconds << " clean=" << r.clean
                      << '\n';
            CHECK(t.laps == 1 && t.enters == 2 && t.exits >= 1 && t.recoveries == 0);
            CHECK(t.driven > 1400 && t.walked > 600);
            CHECK(t.streaming.loads > 150 && t.streaming.unloads > 50 && t.streaming.rebases > 0);
            CHECK(t.peakBytes < 128u * 1024u * 1024u && t.navigation.failed == 0);
            CHECK(t.navRetries == 0 &&
                  t.navTileBytes > 0); // every resident cell's tile was requested
            CHECK(r.sawNearCar && r.sawFarCar && r.sawFrozen && r.sawNearPed);
            CHECK(t.crowd.arrivals > 10 && t.traffic.intersectionEntries > 20);
            CHECK(t.traffic.minimumGap > .2f);
            CHECK(r.clean);
            // Bit-identical replay of the deterministic simulation.
            const auto a = Run(archive, size, true, 2400, 99, 24, 12),
                       b = Run(archive, size, true, 2400, 99, 24, 12);
            std::cout << "determinism hash=" << std::hex << a.hash << std::dec << '\n';
            CHECK(a.hash == b.hash && a.clean && b.clean);
            // Asynchronous streaming as in the game binary.
            const auto c = Run(archive, size, false, 3600, 99, 24, 12);
            std::cout << "async ticks=" << c.telemetry.ticks
                      << " loads=" << c.telemetry.streaming.loads
                      << " peak_stream_ms=" << c.telemetry.peakStreamMilliseconds << '\n';
            CHECK(c.clean && c.telemetry.streaming.failures == 0 &&
                  c.telemetry.streaming.loads > 50);
        } else {
            // Soak: repeated laps until the wall-clock budget; per-lap counters
            // at the same autopilot point must not grow.
            SandboxOptions o;
            o.archive = archive;
            o.widthCells = o.depthCells = size;
            o.deterministic = true;
            o.pedestrians = 60;
            o.cars = 36;
            SandboxGame game(o);
            game.SetAutopilot(true);
            const auto start = std::chrono::steady_clock::now();
            std::uint64_t lastLap = 0;
            std::size_t firstBodies = 0, firstTiles = 0;
            while (std::chrono::duration<double>(std::chrono::steady_clock::now() - start).count() <
                   soakMinutes * 60) {
                game.Step({});
                const auto &t = game.GetTelemetry();
                if (t.laps != lastLap) {
                    lastLap = t.laps;
                    if (lastLap == 1) {
                        firstBodies = t.bodies;
                        firstTiles = t.navTiles;
                    }
                    std::cout << "lap=" << t.laps << " elapsed_s="
                              << std::chrono::duration<double>(std::chrono::steady_clock::now() -
                                                               start)
                                     .count()
                              << " ticks=" << t.ticks << " bodies=" << t.bodies
                              << " nav_tiles=" << t.navTiles
                              << " resident_cells=" << t.streaming.residentCells
                              << " peak_bytes=" << t.peakBytes << " loads=" << t.streaming.loads
                              << " rebases=" << t.streaming.rebases << " walked=" << t.walked
                              << " driven=" << t.driven << " hash=" << std::hex << game.Hash()
                              << std::dec << std::endl;
                    // Bodies vary with traffic proxies and the parked car's cells; the
                    // invariant is that none are orphaned and nothing grows lap over lap.
                    CHECK(t.unaccountedBodies == 0 && t.recoveries == 0);
                    CHECK(t.bodies <= firstBodies + 64 && t.navTiles <= firstTiles + 16);
                }
            }
            const auto t = game.GetTelemetry();
            std::cout << "soak minutes=" << soakMinutes << " laps=" << t.laps
                      << " ticks=" << t.ticks << " walked=" << t.walked << " driven=" << t.driven
                      << '\n';
            CHECK(t.laps >= 2);
            CHECK(game.Shutdown());
        }
    } catch (const std::exception &e) {
        std::cerr << "sandbox exception: " << e.what() << '\n';
        ++failures;
    }
    std::error_code ignored;
    std::filesystem::remove_all(dir, ignored);
    std::cout << "sandbox failures=" << failures << '\n';
    return failures ? 1 : 0;
}
