#pragma once
#include "Engine/Jobs/JobSystem.hpp"
#include "NavMesh.hpp"
#include <map>
#include <memory>
#include <string>
// P23 streaming-cell awareness: navigation tiles are built on Jobs workers from
// cell geometry and published on the owner thread under a per-pump tile budget.
// Removing a cell cancels its pending build and removes its resident tile, so
// navigation residency follows world streaming. Jobs capture only immutable
// copies (configuration, shared geometry), never the NavMesh.
namespace Engine::Navigation {
struct TileStreamTelemetry {
    std::size_t pending = 0;
    std::uint64_t requested = 0, added = 0, removed = 0, cancelled = 0, empty = 0, failed = 0,
                  rejected = 0;
    double maxBuildMilliseconds = 0, pumpMilliseconds = 0;
    std::string lastError;
};
class NavTileStreamer {
  public:
    NavTileStreamer(NavMesh &navigation, Jobs::JobSystem &jobs, std::size_t maxPending = 16);
    NavTileStreamer(const NavTileStreamer &) = delete;
    NavTileStreamer &operator=(const NavTileStreamer &) = delete;
    // Replaces any pending build for the key; false when the queue is full.
    bool Request(TileKey key, std::shared_ptr<const TileGeometry> geometry);
    // Cancels a pending build and removes the resident tile, if any.
    bool Remove(TileKey key);
    bool IsPending(TileKey key) const;
    // Publishes up to maxTiles finished builds (ascending key order).
    const TileStreamTelemetry &Pump(std::size_t maxTiles = 2);
    const TileStreamTelemetry &GetTelemetry() const noexcept { return m_Telemetry; }

  private:
    struct Pending {
        std::shared_future<void> done;
        std::shared_ptr<BuildResult> result;
    };
    NavMesh *m_Nav;
    Jobs::JobSystem *m_Jobs;
    std::size_t m_MaxPending;
    std::map<TileKey, Pending> m_Pending;
    TileStreamTelemetry m_Telemetry;
};
} // namespace Engine::Navigation
