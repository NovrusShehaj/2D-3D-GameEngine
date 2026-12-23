#pragma once
#include "Engine/Math/DebugLine3D.hpp"
#include "Engine/Math/Vec2.hpp"
#include "Engine/Math/Vec3.hpp"
#include <array>
#include <cstdint>
#include <memory>
#include <string>
#include <vector>
// P23: tiled navigation meshes built with Recast and queried with Detour. No
// Recast/Detour type is exposed. Coordinates are metres, Y-up, in a fixed
// navigation frame: callers that rebase a streamed world convert to/from it
// (World::Position::RelativeTo gives the offset). Tile (x, z) covers
// [x * tileSize, (x + 1) * tileSize) on X/Z, so tiles align with streaming cells.
namespace Engine::Navigation {
// Area 0 is not walkable; 1..62 are user areas with per-filter costs.
constexpr std::uint8_t kNullArea = 0, kGroundArea = 1, kMaxArea = 62;
struct NavMeshConfig {
    float tileSize = 32; // must be an integer multiple of cellSize
    float cellSize = .25f, cellHeight = .2f;
    float agentHeight = 1.8f, agentRadius = .4f, agentMaxClimb = .45f, agentMaxSlopeDegrees = 40;
    float regionMinSize = 4, regionMergeSize = 12; // in cells (squared internally)
    float maxEdgeLength = 12, maxSimplificationError = 1.3f;
    float detailSampleDistance = 6, detailSampleMaxError = 1;
    int maxTiles = 256, maxPolysPerTile = 4096;
};
void Validate(const NavMeshConfig &config);
struct TileKey {
    std::int32_t x = 0, z = 0;
    friend bool operator<(TileKey a, TileKey b) { return a.x < b.x || (a.x == b.x && a.z < b.z); }
    friend bool operator==(TileKey a, TileKey b) { return a.x == b.x && a.z == b.z; }
};
// Convex XZ polygon prism marking an area (roads, sidewalks, no-go zones).
struct AreaVolume {
    std::vector<Vec2> polygon; // x = world X, y = world Z
    float minY = -10000, maxY = 10000;
    std::uint8_t area = kGroundArea;
};
// Triangle soup in the navigation frame. Include geometry overlapping the tile
// border (agentRadius + 3 cells) so neighbouring tiles connect.
struct TileGeometry {
    std::vector<Vec3> vertices;
    std::vector<std::uint32_t> indices;
    std::vector<std::uint8_t> triangleAreas; // optional, one per triangle (default ground)
    std::vector<AreaVolume> areaVolumes;
};
// Immutable built tile; safe to share between threads and navigation meshes.
class NavTile {
  public:
    ~NavTile();
    NavTile(const NavTile &) = delete;
    NavTile &operator=(const NavTile &) = delete;
    TileKey GetKey() const noexcept { return m_Key; }
    std::size_t GetBytes() const noexcept;
    std::size_t GetPolygonCount() const noexcept { return m_Polygons; }

  private:
    friend struct TileBuilder;
    friend class NavMesh;
    NavTile() = default;
    TileKey m_Key;
    unsigned char *m_Data = nullptr;
    int m_Size = 0;
    std::size_t m_Polygons = 0;
};
struct BuildResult {
    std::shared_ptr<const NavTile> tile; // null when empty or failed
    bool empty = false;                  // valid input without walkable surface
    std::string error;
    double milliseconds = 0;
};
// Pure CPU work with no shared state: call from any thread (e.g. a Jobs worker).
BuildResult BuildTile(const NavMeshConfig &config, TileKey key, const TileGeometry &geometry);
struct QueryFilter {
    std::array<float, 64> areaCost{};
    std::uint64_t excludedAreas = 0; // bit per area id
    QueryFilter() { areaCost.fill(1); }
};
enum class PathStatus { Complete, Partial, NoPath, Invalid };
struct Path {
    PathStatus status = PathStatus::NoPath;
    std::vector<Vec3> points;
    std::vector<std::uint8_t> areas; // area of the polygon starting at each point
    float length = 0;
};
struct RayHit {
    bool blocked = false;
    float fraction = 1;
    Vec3 normal;
};
struct NearestPoint {
    bool found = false;
    Vec3 position;
    std::uint8_t area = kNullArea;
};
// Owner-thread object. Tiles are copied on AddTile; NavTile stays immutable.
class NavMesh {
  public:
    explicit NavMesh(NavMeshConfig config = {});
    ~NavMesh();
    NavMesh(const NavMesh &) = delete;
    NavMesh &operator=(const NavMesh &) = delete;
    const NavMeshConfig &GetConfig() const noexcept;
    // Replaces an existing tile with the same key. Returns false when the tile
    // was built for different settings or capacity is exhausted.
    bool AddTile(const std::shared_ptr<const NavTile> &tile);
    bool RemoveTile(TileKey key);
    bool HasTile(TileKey key) const;
    std::vector<TileKey> GetTiles() const;
    std::size_t GetTileCount() const noexcept;
    std::size_t GetTileBytes() const noexcept;
    std::size_t GetPolygonCount() const noexcept;
    // Incremented by every tile add/remove; cached paths compare it.
    std::uint64_t GetGeneration() const noexcept;
    TileKey TileAt(Vec3 position) const;
    NearestPoint FindNearest(Vec3 position, Vec3 extents = {1, 2, 1},
                             const QueryFilter &filter = {}) const;
    Path FindPath(Vec3 start, Vec3 end, const QueryFilter &filter = {}, Vec3 extents = {1, 2, 1},
                  std::size_t maxPoints = 256) const;
    // Walkability ray along the surface from start towards end (2D on the mesh).
    RayHit Raycast(Vec3 start, Vec3 end, const QueryFilter &filter = {}) const;
    // Deterministic area-weighted random point; seed is advanced.
    NearestPoint RandomPoint(std::uint32_t &seed, const QueryFilter &filter = {}) const;
    std::vector<DebugLine3D> DebugDraw() const;

  private:
    friend class Crowd;
    struct Impl;
    std::unique_ptr<Impl> m_Impl;
};
} // namespace Engine::Navigation
