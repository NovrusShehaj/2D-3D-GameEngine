#include "Engine/Navigation/TileStreamer.hpp"
#include <chrono>
#include <stdexcept>
namespace Engine::Navigation {
NavTileStreamer::NavTileStreamer(NavMesh &navigation, Jobs::JobSystem &jobs, std::size_t maxPending)
    : m_Nav(&navigation), m_Jobs(&jobs), m_MaxPending(maxPending) {
    if (maxPending == 0 || maxPending > 4096)
        throw std::invalid_argument("invalid navigation tile queue");
}
bool NavTileStreamer::Request(TileKey key, std::shared_ptr<const TileGeometry> geometry) {
    if (!geometry)
        throw std::invalid_argument("null navigation geometry");
    if (m_Pending.erase(key))
        ++m_Telemetry.cancelled;
    if (m_Pending.size() >= m_MaxPending) {
        ++m_Telemetry.rejected;
        return false;
    }
    auto result = std::make_shared<BuildResult>();
    const auto config = m_Nav->GetConfig();
    try {
        auto done = m_Jobs->Submit(
            [config, key, geometry, result] { *result = BuildTile(config, key, *geometry); });
        m_Pending[key] = {std::move(done), std::move(result)};
    } catch (const std::exception &) {
        ++m_Telemetry.rejected; // job queue full or shutting down
        return false;
    }
    ++m_Telemetry.requested;
    m_Telemetry.pending = m_Pending.size();
    return true;
}
bool NavTileStreamer::Remove(TileKey key) {
    bool changed = false;
    if (m_Pending.erase(key)) {
        ++m_Telemetry.cancelled;
        changed = true;
    }
    if (m_Nav->RemoveTile(key)) {
        ++m_Telemetry.removed;
        changed = true;
    }
    m_Telemetry.pending = m_Pending.size();
    return changed;
}
bool NavTileStreamer::IsPending(TileKey key) const { return m_Pending.count(key) != 0; }
const TileStreamTelemetry &NavTileStreamer::Pump(std::size_t maxTiles) {
    const auto start = std::chrono::steady_clock::now();
    std::size_t published = 0;
    for (auto it = m_Pending.begin(); it != m_Pending.end() && published < maxTiles;) {
        if (it->second.done.wait_for(std::chrono::seconds(0)) != std::future_status::ready) {
            ++it;
            continue;
        }
        it->second.done.get(); // rethrows job failures (BuildTile itself does not throw)
        const auto &r = *it->second.result;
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
    m_Telemetry.pending = m_Pending.size();
    m_Telemetry.pumpMilliseconds =
        std::chrono::duration<double, std::milli>(std::chrono::steady_clock::now() - start).count();
    return m_Telemetry;
}
} // namespace Engine::Navigation
