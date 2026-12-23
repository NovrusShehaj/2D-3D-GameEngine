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
// P25: typed static props of a v2 cell (cell-local position of the footprint
// centre at ground level, yaw about +Y, half extents of the body).
enum class PropKind : std::uint32_t { House = 0, Block = 1, Tower = 2, Tree = 3, Lamp = 4 };
struct CellProp {
    PropKind kind = PropKind::House;
    Vec3 position;
    float yaw = 0;
    Vec3 halfExtents{1, 1, 1};
};
// Per-sample terrain surface of a v2 cell (vertex colours, navigation areas).
enum class Surface : std::uint8_t { Grass = 0, Road = 1, Sidewalk = 2, Plaza = 3, Dirt = 4 };
struct CellPayload {
    std::uint32_t version = 1;
    TerrainTile terrain;
    std::vector<Render3D::ModelData> terrainLods;
    std::vector<LodLevel> lodErrors;
    std::vector<Vec3> props;
    // v1: detailedProp is one house instanced at every props position.
    // v2: detailedProp is all typedProps merged in cell space (draw once at the
    // cell origin); aggregateProps is the building-only HLOD proxy.
    Render3D::ModelData detailedProp, aggregateProps;
    std::vector<CellProp> typedProps;
    std::vector<Surface> surface; // v2: samples x samples, row-major (z, x)
    std::size_t cpuBytes = 0, gpuBytes = 0;
};
// Cook explicit terrain/prop source into a portable cell entry. Decoding builds
// render LODs and an HLOD proxy off-thread; no GL or physics work is done there.
std::vector<unsigned char> CookCell(const TerrainTile &terrain, const std::vector<Vec3> &props);
// v2: typed props (<= 256) and an optional per-sample surface map.
std::vector<unsigned char> CookCell(const TerrainTile &terrain, const std::vector<CellProp> &props,
                                    const std::vector<Surface> &surface);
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
    // Wall-clock budget per Update. Each Update still makes minimal progress
    // (one ready upload, one new request; a rebase once beyond 2x threshold)
    // when the budget is already spent; such updates count as budgetOverruns.
    double mainThreadMilliseconds = 2, originThreshold = 2048, originGrid = 1024;
};
struct StreamingTelemetry {
    std::size_t residentCells = 0, pendingCells = 0, residentBytes = 0, reservedBytes = 0,
                peakBytes = 0, uploadedBytes = 0;
    // Quarantined cells are permanently invalid cooked data or archive entries
    // (missing, over the read budget, checksum mismatch). A transient backend
    // upload or archive I/O failure is retried with backoff and not counted here.
    std::size_t quarantinedCells = 0;
    std::size_t failedCells = 0; // deprecated alias of quarantinedCells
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
