#include "Engine/Navigation/TileStreamer.hpp"
#include <algorithm>
#include <atomic>
#include <chrono>
#include <mutex>
#include <stdexcept>
namespace Engine::Navigation {
std::size_t GeometryBytes(const TileGeometry &g) noexcept {
    std::size_t bytes = g.vertices.size() * sizeof(Vec3) +
                        g.indices.size() * sizeof(std::uint32_t) + g.triangleAreas.size();
    for (const auto &v : g.areaVolumes)
        bytes += sizeof(AreaVolume) + v.polygon.size() * sizeof(Vec2);
    return bytes;
}
// Shared between the owner and one job. The geometry pointer is released on
// cancellation; the job takes it under the mutex before building.
struct NavTileStreamer::Build {
    std::mutex mutex;
    std::shared_ptr<const TileGeometry> geometry;
    std::size_t bytes = 0;
    std::atomic<bool> cancelled{false}, skipped{false};
    BuildResult result;
    void Cancel() {
        cancelled.store(true);
        std::lock_guard<std::mutex> lock(mutex);
        geometry.reset();
    }
};
NavTileStreamer::NavTileStreamer(NavMesh &navigation, Jobs::JobSystem &jobs, std::size_t maxPending)
    : m_Nav(&navigation), m_Jobs(&jobs), m_MaxPending(maxPending) {
    if (maxPending == 0 || maxPending > 4096)
        throw std::invalid_argument("invalid navigation tile queue");
}
NavTileStreamer::~NavTileStreamer() {
    for (auto &[key, pending] : m_Pending) {
        (void)key;
        pending.build->Cancel();
    }
    for (auto &pending : m_Pending)
        pending.second.done.wait();
    for (auto &pending : m_Retired)
        pending.done.wait();
}
void NavTileStreamer::Retire(Pending pending) {
    pending.build->Cancel();
    ++m_Telemetry.cancelled;
    m_Retired.push_back(std::move(pending));
}
void NavTileStreamer::Reap() {
    m_Retired.erase(std::remove_if(m_Retired.begin(), m_Retired.end(),
                                   [this](const Pending &p) {
                                       if (p.done.wait_for(std::chrono::seconds(0)) !=
                                           std::future_status::ready)
                                           return false;
                                       m_Telemetry.skipped += p.build->skipped.load() ? 1u : 0u;
                                       return true;
                                   }),
                    m_Retired.end());
}
void NavTileStreamer::Refresh() {
    m_Telemetry.pending = m_Pending.size();
    m_Telemetry.retired = m_Retired.size();
    std::size_t bytes = 0;
    for (const auto &[key, pending] : m_Pending) {
        (void)key;
        if (pending.done.wait_for(std::chrono::seconds(0)) != std::future_status::ready)
            bytes += pending.build->bytes;
    }
    m_Telemetry.inputBytes = bytes;
}
bool NavTileStreamer::Request(TileKey key, std::shared_ptr<const TileGeometry> geometry) {
    if (!geometry)
        throw std::invalid_argument("null navigation geometry");
    Reap();
    if (auto it = m_Pending.find(key); it != m_Pending.end()) {
        Retire(std::move(it->second));
        m_Pending.erase(it);
    }
    if (InFlight() >= m_MaxPending) {
        ++m_Telemetry.rejected;
        Refresh();
        return false;
    }
    auto build = std::make_shared<Build>();
    build->bytes = GeometryBytes(*geometry);
    build->geometry = std::move(geometry);
    const auto config = m_Nav->GetConfig();
    try {
        auto done = m_Jobs->Submit([config, key, build] {
            std::shared_ptr<const TileGeometry> input;
            {
                std::lock_guard<std::mutex> lock(build->mutex);
                input = std::move(build->geometry);
            }
            if (!input || build->cancelled.load()) {
                build->skipped.store(true); // cancelled before it started: no Recast work
                return;
            }
            build->result = BuildTile(config, key, *input);
        });
        m_Pending[key] = {std::move(done), std::move(build)};
    } catch (const std::exception &) {
        ++m_Telemetry.rejected; // job queue full or shutting down
        Refresh();
        return false;
    }
    ++m_Telemetry.requested;
    Refresh();
    return true;
}
bool NavTileStreamer::Remove(TileKey key) {
    bool changed = false;
    if (auto it = m_Pending.find(key); it != m_Pending.end()) {
        Retire(std::move(it->second));
        m_Pending.erase(it);
        changed = true;
    }
    if (m_Nav->RemoveTile(key)) {
        ++m_Telemetry.removed;
        changed = true;
    }
    Refresh();
    return changed;
}
bool NavTileStreamer::IsPending(TileKey key) const { return m_Pending.count(key) != 0; }
const TileStreamTelemetry &NavTileStreamer::Pump(std::size_t maxTiles) {
    const auto start = std::chrono::steady_clock::now();
    Reap();
    std::size_t published = 0;
    for (auto it = m_Pending.begin(); it != m_Pending.end() && published < maxTiles;) {
        if (it->second.done.wait_for(std::chrono::seconds(0)) != std::future_status::ready) {
            ++it;
            continue;
        }
        it->second.done.get(); // rethrows job failures (BuildTile itself does not throw)
        const auto &r = it->second.build->result;
        m_Telemetry.maxBuildMilliseconds =
            std::max(m_Telemetry.maxBuildMilliseconds, r.milliseconds);
        if (r.tile) {
            if (m_Nav->AddTile(r.tile))
                ++m_Telemetry.added;
            else {
                ++m_Telemetry.failed;
                m_Telemetry.lastError = "navigation tile rejected by the mesh";
            }
        } else if (r.empty) {
            m_Nav->RemoveTile(it->first);
            ++m_Telemetry.empty;
        } else {
            ++m_Telemetry.failed;
            m_Telemetry.lastError = r.error;
        }
        ++published;
        it = m_Pending.erase(it);
    }
    Refresh();
    m_Telemetry.pumpMilliseconds =
        std::chrono::duration<double, std::milli>(std::chrono::steady_clock::now() - start).count();
    return m_Telemetry;
}
} // namespace Engine::Navigation
