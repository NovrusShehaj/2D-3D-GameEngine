#pragma once
#include "Engine/Assets/PackedArchive.hpp"
#include "Engine/Jobs/JobSystem.hpp"
#include "Terrain.hpp"
#include <cstdint>
#include <functional>
#include <memory>
namespace Engine::World {
struct Position {
    double x = 0, y = 0, z = 0;
    Vec3 RelativeTo(Position origin) const;
};
struct CellKey {
    std::int32_t x = 0, z = 0;
    friend bool operator<(CellKey a, CellKey b) { return a.x < b.x || (a.x == b.x && a.z < b.z); }
    friend bool operator==(CellKey a, CellKey b) { return a.x == b.x && a.z == b.z; }
};
std::string CellName(CellKey key);
struct CellPayload {
    TerrainTile terrain;
    std::vector<Render3D::ModelData> terrainLods;
    std::vector<LodLevel> lodErrors;
    std::vector<Vec3> props;
    Render3D::ModelData detailedProp, aggregateProps;
    std::size_t cpuBytes = 0, gpuBytes = 0;
};
// Cook explicit terrain/prop source into a portable cell entry. Decoding builds
// render LODs and an HLOD proxy off-thread; no GL or physics work is done there.
std::vector<unsigned char> CookCell(const TerrainTile &terrain, const std::vector<Vec3> &props);
std::shared_ptr<CellPayload> DecodeCell(const std::vector<unsigned char> &bytes,
                                        std::size_t maxPayloadBytes = 64u * 1024u * 1024u);
struct StreamingVolume {
    Position center;
    double loadRadius = 48, unloadRadius = 80;
};
struct StreamingConfig {
    double cellSize = 32;
    std::int32_t minX = 0, minZ = 0, maxX = 255, maxZ = 255;
    std::size_t memoryCeiling = 128u * 1024u * 1024u, maxCellBytes = 1024u * 1024u,
                maxConcurrent = 2, maxResidentCells = 128;
    std::size_t maxUploadsPerFrame = 1, maxUploadBytes = 512u * 1024u;
    double mainThreadMilliseconds = 2, originThreshold = 2048, originGrid = 1024;
};
struct StreamingTelemetry {
    std::size_t residentCells = 0, pendingCells = 0, residentBytes = 0, reservedBytes = 0,
                peakBytes = 0, uploadedBytes = 0;
    std::size_t failedCells = 0;
    std::uint64_t loads = 0, unloads = 0, cancelled = 0, failures = 0, rebases = 0,
                  budgetOverruns = 0;
    double mainThreadMilliseconds = 0;
};
struct CellResource {
    // CPU/backend-owned residency excluding the source payload. The callback
    // must account GPU/physics payload bytes and destroy resources on this thread.
    std::shared_ptr<void> owner;
    std::size_t bytes = 0;
};
struct StreamingBackend {
    std::function<CellResource(CellKey, const std::shared_ptr<const CellPayload> &, Vec3)> upload;
    // Called before publishing a new origin; must shift live physics/render state.
    std::function<void(Vec3)> rebase;
};
struct ResidentCell {
    CellKey key;
    // Borrows expire at the next Update or Shutdown. Do not retain resources.
    const CellPayload *payload = nullptr;
    const CellResource *resource = nullptr;
};
class WorldStreamer {
  public:
    WorldStreamer(std::shared_ptr<const Assets::PackedArchive> archive, Jobs::JobSystem &jobs,
                  StreamingBackend backend, StreamingConfig config = {});
    ~WorldStreamer();
    WorldStreamer(const WorldStreamer &) = delete;
    WorldStreamer &operator=(const WorldStreamer &) = delete;
    StreamingTelemetry Update(const std::vector<StreamingVolume> &volumes);
    std::vector<ResidentCell> GetResidentCells() const;
    Position GetOrigin() const;
    Position CellPosition(CellKey key) const;
    StreamingTelemetry GetTelemetry() const;
    std::string GetLastError() const;
    void Shutdown();

  private:
    struct Impl;
    std::unique_ptr<Impl> m_Impl;
};
} // namespace Engine::World
