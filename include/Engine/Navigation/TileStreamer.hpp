#pragma once
#include "Engine/Jobs/JobSystem.hpp"
#include "NavMesh.hpp"
#include <map>
#include <memory>
#include <string>
#include <vector>
// P23 streaming-cell awareness: navigation tiles are built on Jobs workers from
// cell geometry and published on the owner thread under a per-pump tile budget.
// Removing a cell cancels its pending build and removes its resident tile, so
// navigation residency follows world streaming. Jobs capture only shared build
// state (configuration, a cancellable geometry reference), never the NavMesh.
//
// maxPending bounds all in-flight work: builds whose request was replaced or
// removed stay counted ("retired") until their job finishes, so cancellation
// cannot bypass the bound. Cancellation is cooperative: a cancelled build drops
// its geometry immediately and, if not started yet, skips the Recast build.
namespace Engine::Navigation {
struct TileStreamTelemetry {
    std::size_t pending = 0, retired = 0; // live requests, cancelled builds still running/queued
    std::size_t inputBytes = 0;           // geometry retained by unfinished, uncancelled builds
    std::uint64_t requested = 0, added = 0, removed = 0, cancelled = 0, skipped = 0, empty = 0,
                  failed = 0, rejected = 0;
    double maxBuildMilliseconds = 0, pumpMilliseconds = 0;
    std::string lastError;
};
std::size_t GeometryBytes(const TileGeometry &geometry) noexcept;
class NavTileStreamer {
  public:
    NavTileStreamer(NavMesh &navigation, Jobs::JobSystem &jobs, std::size_t maxPending = 16);
    // Waits for this streamer's outstanding builds (they reference shared state only).
    ~NavTileStreamer();
    NavTileStreamer(const NavTileStreamer &) = delete;
    NavTileStreamer &operator=(const NavTileStreamer &) = delete;
    // Replaces (cancels) any pending build for the key. Returns false when the
    // in-flight bound (pending + retired) or the job queue is full: the caller
    // keeps the request and retries later.
    bool Request(TileKey key, std::shared_ptr<const TileGeometry> geometry);
    // Cancels a pending build and removes the resident tile, if any.
    bool Remove(TileKey key);
    bool IsPending(TileKey key) const;
    std::size_t InFlight() const noexcept { return m_Pending.size() + m_Retired.size(); }
    // Publishes up to maxTiles finished builds (ascending key order) and reaps
    // finished retired builds.
    const TileStreamTelemetry &Pump(std::size_t maxTiles = 2);
    const TileStreamTelemetry &GetTelemetry() const noexcept { return m_Telemetry; }

  private:
    struct Build;
    struct Pending {
        std::shared_future<void> done;
        std::shared_ptr<Build> build;
    };
    void Retire(Pending pending);
    void Reap();
    void Refresh();
    NavMesh *m_Nav;
    Jobs::JobSystem *m_Jobs;
    std::size_t m_MaxPending;
    std::map<TileKey, Pending> m_Pending;
    std::vector<Pending> m_Retired;
    TileStreamTelemetry m_Telemetry;
};
} // namespace Engine::Navigation
