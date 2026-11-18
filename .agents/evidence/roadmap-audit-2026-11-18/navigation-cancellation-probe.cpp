#include <Engine/Navigation/TileStreamer.hpp>
#include <future>
#include <iostream>
int main() {
    Engine::Jobs::JobSystem jobs(1, 128);
    Engine::Navigation::NavMesh nav;
    Engine::Navigation::NavTileStreamer streamer(nav, jobs, 1);
    std::promise<void> entered, release;
    auto start = entered.get_future();
    auto gate = release.get_future().share();
    auto first = jobs.Submit([&entered, gate] { entered.set_value(); gate.wait(); });
    start.wait();
    auto geometry = std::make_shared<Engine::Navigation::TileGeometry>();
    int accepted = 0;
    for (int i = 0; i < 32; ++i) {
        if (streamer.Request({i, 0}, geometry)) ++accepted;
        streamer.Remove({i, 0});
    }
    const auto queued = jobs.GetStatistics().queued;
    const auto pending = streamer.GetTelemetry().pending;
    const auto owners = geometry.use_count();
    release.set_value();
    first.get();
    jobs.Shutdown();
    std::cout << "configured_max_pending=1 accepted_then_cancelled=" << accepted
              << " reported_pending=" << pending << " queued_navigation_jobs=" << queued
              << " retained_geometry_owners=" << owners << '\n';
    return accepted == 32 && queued == 32 && pending == 0 && owners >= 33 ? 0 : 1;
}
