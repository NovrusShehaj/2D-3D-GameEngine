#include "Engine/World/WorldStreaming.hpp"
#include <chrono>
#include <filesystem>
#include <iostream>
#include <stdexcept>
#include <thread>
using namespace Engine;
using namespace Engine::World;
namespace {
void Need(bool condition, const char *message) {
    if (!condition)
        throw std::runtime_error(message);
}
struct Resource {
    int &live;
    explicit Resource(int &count) : live(count) { ++live; }
    ~Resource() { --live; }
};
StreamingConfig Config() {
    StreamingConfig config;
    config.maxX = 3;
    config.maxZ = 0;
    config.maxCellBytes = 256u * 1024u;
    config.memoryCeiling = 1024u * 1024u;
    config.mainThreadMilliseconds = 100;
    return config;
}
StreamingBackend Backend(int &live) {
    return {[&live](CellKey, const auto &, Vec3) {
                return CellResource{std::make_shared<Resource>(live), 128};
            },
            [](Vec3) {}};
}
void Settle(WorldStreamer &streamer, Jobs::JobSystem &jobs,
            const std::vector<StreamingVolume> &volumes) {
    for (int i = 0; i < 12; ++i) {
        const auto stats = streamer.Update(volumes);
        Need(stats.residentBytes + stats.reservedBytes <= 1024u * 1024u,
             "reservation exceeded small ceiling");
        jobs.WaitIdle();
    }
}
} // namespace
int main() {
    const auto root = std::filesystem::temp_directory_path() /
                      ("stream-policy-" +
                       std::to_string(std::chrono::steady_clock::now().time_since_epoch().count()));
    try {
        std::filesystem::create_directories(root);
        TerrainTile terrain;
        terrain.samples = 17;
        terrain.spacing = 2;
        terrain.heights.resize(17 * 17, 0);
        Assets::PackedArchive::CookGenerated(
            root / "world.pack",
            {CellName({0, 0}), CellName({1, 0}), CellName({2, 0}), CellName({3, 0})},
            [&](const std::string &) { return CookCell(terrain, {}); });
        auto archive = std::make_shared<Assets::PackedArchive>(root / "world.pack");
        Jobs::JobSystem jobs(1);
        int live = 0;
        {
            WorldStreamer streamer(archive, jobs, Backend(live), Config());
            Settle(streamer, jobs, {{{16, 0, 16}, 1, 40}});
            Need(live == 1 && streamer.GetTelemetry().loads == 1, "initial cell missing");
            Settle(streamer, jobs, {{{40, 0, 16}, 1, 40}});
            Need(live == 2 && streamer.GetTelemetry().unloads == 0,
                 "unload hysteresis discarded retained cell");
            Settle(streamer, jobs, {{{80, 0, 16}, 1, 40}});
            Need(live == 2 && streamer.GetTelemetry().unloads == 1,
                 "cell outside hysteresis was retained");
            bool ownerRejected = false;
            auto ownerTest = jobs.Submit([&] {
                try {
                    (void)streamer.GetTelemetry();
                } catch (const std::logic_error &) {
                    ownerRejected = true;
                }
            });
            ownerTest.get();
            Need(ownerRejected, "worker accessed streamer state");
            Settle(streamer, jobs, {});
            Need(live == 0 && streamer.GetTelemetry().residentBytes == 0,
                 "unloading retained backend resources");
        }
        {
            std::promise<void> release;
            auto gate = release.get_future().share();
            auto blocked = jobs.Submit([gate] { gate.wait(); });
            WorldStreamer streamer(archive, jobs, Backend(live), Config());
            streamer.Update({{{16, 0, 16}, 1, 40}});
            streamer.Update({});
            release.set_value();
            blocked.get();
            Settle(streamer, jobs, {});
            Need(streamer.GetTelemetry().cancelled == 1 && live == 0 &&
                     streamer.GetTelemetry().reservedBytes == 0,
                 "cancelled decode published or retained its reservation");
            Settle(streamer, jobs, {{{16, 0, 16}, 1, 40}});
            Need(live == 1, "cancelled cell could not be requested again");
        }
        Need(live == 0, "streamer destructor leaked");
        {
            // P25 regression: a budget already spent on entry (slow sanitizer
            // builds, a loaded machine) must not starve streaming. Each Update
            // still requests and publishes one cell and reports the overrun.
            auto config = Config();
            config.mainThreadMilliseconds = 1e-9;
            WorldStreamer streamer(archive, jobs, Backend(live), config);
            Settle(streamer, jobs, {{{64, 0, 16}, 80, 120}});
            const auto stats = streamer.GetTelemetry();
            std::cout << "exhausted budget loads=" << stats.loads << " live=" << live
                      << " overruns=" << stats.budgetOverruns << '\n';
            Need(stats.loads == 4 && live == 4 && stats.budgetOverruns > 0,
                 "an exhausted streaming budget starved requests or uploads");
            Settle(streamer, jobs, {});
            Need(live == 0, "starvation regression leaked resources");
        }
        {
            auto failing = Backend(live);
            unsigned calls = 0;
            failing.upload = [&](CellKey, const auto &, Vec3) -> CellResource {
                ++calls;
                throw std::runtime_error("intentional backend failure");
            };
            WorldStreamer streamer(archive, jobs, std::move(failing), Config());
            Settle(streamer, jobs, {{{16, 0, 16}, 1, 40}});
            Need(calls == 1 && streamer.GetTelemetry().failures == 1 &&
                     streamer.GetTelemetry().failedCells == 1 &&
                     streamer.GetLastError() == "intentional backend failure" && live == 0,
                 "backend failure was not contained and quarantined");
        }
        Assets::PackedArchive::CookGenerated(
            root / "bad.pack", {CellName({0, 0})},
            [](const std::string &) { return std::vector<unsigned char>{1, 2, 3}; });
        {
            auto bad = std::make_shared<Assets::PackedArchive>(root / "bad.pack");
            WorldStreamer streamer(bad, jobs, Backend(live), Config());
            Settle(streamer, jobs, {{{16, 0, 16}, 1, 40}});
            Need(streamer.GetTelemetry().failures == 1 &&
                     streamer.GetTelemetry().failedCells == 1 && !streamer.GetLastError().empty() &&
                     live == 0,
                 "malformed cell did not remain quarantined");
        }
        jobs.Shutdown();
        std::filesystem::remove_all(root);
        std::cout << "streaming policy passed: small ceiling, hysteresis, owner confinement, "
                     "cancellation/retry, backend failure, malformed quarantine; live=0\n";
        return 0;
    } catch (const std::exception &error) {
        std::cerr << error.what() << '\n';
        std::filesystem::remove_all(root);
        return 1;
    }
}
