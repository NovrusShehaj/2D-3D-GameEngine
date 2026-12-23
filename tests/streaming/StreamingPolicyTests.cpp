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
            // A backend exception is transient: the cell is retried after the
            // bounded per-cell backoff, not permanently quarantined. The first
            // failure is still contained and reported.
            auto failing = Backend(live);
            unsigned calls = 0;
            failing.upload = [&](CellKey, const auto &, Vec3) -> CellResource {
                ++calls;
                throw std::runtime_error("intentional backend failure");
            };
            WorldStreamer streamer(archive, jobs, std::move(failing), Config());
            const std::vector<StreamingVolume> retryVolume{{{16, 0, 16}, 1, 40}};
            streamer.Update(retryVolume); // request; the decode runs off-thread
            jobs.WaitIdle();
            const auto first = streamer.Update(retryVolume); // upload attempt fails
            Need(calls == 1 && first.failures == 1 && first.quarantinedCells == 0 &&
                     first.failedCells == 0 && live == 0 &&
                     streamer.GetLastError() == "intentional backend failure",
                 "backend failure was not contained and reported as retryable");
            // After the 100 ms first backoff expires, the same streamer retries
            // the same cell; a transient failure must not become a blacklist.
            std::this_thread::sleep_for(std::chrono::milliseconds(120));
            streamer.Update(retryVolume);
            jobs.WaitIdle();
            streamer.Update(retryVolume);
            Need(calls == 2 && streamer.GetTelemetry().failures == 2 &&
                     streamer.GetTelemetry().quarantinedCells == 0 &&
                     streamer.GetTelemetry().failedCells == 0,
                 "transient backend failure became a permanent blacklist");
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
        {
            // Archive content validation failures are permanent too: an entry
            // over the 64 KiB read budget must be quarantined once, not retried.
            Assets::PackedArchive::CookGenerated(
                root / "oversized.pack", {CellName({0, 0})},
                [](const std::string &) { return std::vector<unsigned char>(70u * 1024u, 0); });
            auto oversized = std::make_shared<Assets::PackedArchive>(root / "oversized.pack");
            WorldStreamer streamer(oversized, jobs, Backend(live), Config());
            const std::vector<StreamingVolume> retryVolume{{{16, 0, 16}, 1, 40}};
            Settle(streamer, jobs, retryVolume);
            const auto first = streamer.GetTelemetry();
            Need(first.failures == 1 && first.quarantinedCells == 1 && first.failedCells == 1 &&
                     streamer.GetLastError() == "archive entry budget" && live == 0,
                 "oversized archive entry was not quarantined as permanent content failure");
            std::this_thread::sleep_for(std::chrono::milliseconds(150));
            Settle(streamer, jobs, retryVolume);
            Need(streamer.GetTelemetry().failures == 1 &&
                     streamer.GetTelemetry().quarantinedCells == 1 && live == 0,
                 "oversized archive entry was retried after quarantine");
        }
        {
            // A backend returning more bytes than the configured reservation is
            // a permanent contract violation, not a retryable upload exception.
            auto oversizedUpload = Backend(live);
            oversizedUpload.upload = [&live](CellKey, const auto &, Vec3) -> CellResource {
                return CellResource{std::make_shared<Resource>(live), 4u * 1024u * 1024u};
            };
            WorldStreamer streamer(archive, jobs, std::move(oversizedUpload), Config());
            const std::vector<StreamingVolume> retryVolume{{{16, 0, 16}, 1, 40}};
            streamer.Update(retryVolume);
            jobs.WaitIdle();
            const auto stats = streamer.Update(retryVolume);
            Need(stats.failures == 1 && stats.quarantinedCells == 1 && stats.failedCells == 1 &&
                     live == 0 && streamer.GetLastError() == "resident payload exceeds reservation",
                 "resident reservation overflow was not quarantined as permanent");
            std::this_thread::sleep_for(std::chrono::milliseconds(150));
            streamer.Update(retryVolume);
            jobs.WaitIdle();
            streamer.Update(retryVolume);
            Need(streamer.GetTelemetry().failures == 1 &&
                     streamer.GetTelemetry().quarantinedCells == 1 && live == 0,
                 "resident reservation overflow was retried after quarantine");
        }
        jobs.Shutdown();
        std::filesystem::remove_all(root);
        std::cout << "streaming policy passed: small ceiling, hysteresis, owner confinement, "
                     "cancellation/retry, transient backend retry, archive/malformed quarantine; "
                     "live=0\n";
        return 0;
    } catch (const std::exception &error) {
        std::cerr << error.what() << '\n';
        std::filesystem::remove_all(root);
        return 1;
    }
}
