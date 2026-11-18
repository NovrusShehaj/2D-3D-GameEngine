#pragma once
// P25 OpenWorld layout: a deterministic description of the sandbox world from
// which the streamed archive is cooked and against which the game queries
// roads, buildings, lamps, navigation geometry and traffic lanes. Global
// coordinates are metres in a fixed frame (x east, z south, y up); streamed
// cells are 32 m squares of 17x17 height samples.
#include "Engine/AI/Traffic.hpp"
#include "Engine/Navigation/NavMesh.hpp"
#include "Engine/World/WorldStreaming.hpp"
#include <filesystem>
#include <vector>
namespace OpenWorld {
using Engine::Vec3;
constexpr double kCellSize = 32;
constexpr int kSamples = 17;
constexpr std::uint8_t kAreaGrass = 1, kAreaSidewalk = 2, kAreaRoad = 3, kAreaPlaza = 4;
struct Lamp {
    Vec3 position; // light position (lamp head), global
};
class Layout {
  public:
    // widthCells x depthCells cells (>= 24 each); the town sits at the centre.
    explicit Layout(int widthCells = 128, int depthCells = 128);
    int Width() const noexcept { return m_Width; }
    int Depth() const noexcept { return m_Depth; }
    double SizeX() const noexcept { return m_Width * kCellSize; }
    double SizeZ() const noexcept { return m_Depth * kCellSize; }
    double Height(double x, double z) const;
    Engine::World::Surface SurfaceAt(double x, double z) const;
    // Typed props of one cell in cell-local coordinates (y absolute).
    std::vector<Engine::World::CellProp> Props(int cx, int cz) const;
    std::vector<Lamp> Lamps(int cx, int cz) const;
    std::vector<unsigned char> CookCell(int cx, int cz) const;
    void CookArchive(const std::filesystem::path &output) const;
    // Navigation geometry for a streamed cell: terrain (with border) and the
    // building boxes of this and neighbouring cells, triangles tagged by surface.
    Engine::Navigation::TileGeometry NavigationGeometry(int cx, int cz) const;
    Engine::AI::TrafficNetwork Traffic() const;
    std::vector<Vec3> PedestrianPoints() const; // sidewalk points in town
    Vec3 PlayerSpawn() const;
    Vec3 VehicleSpawn() const;            // facing +X (east) on the east-west highway
    std::vector<Vec3> DriveRoute() const; // town -> east end -> west end -> town
    std::vector<Vec3> WalkRoute() const;  // town -> north along the highway shoulder
    double TownMinX() const noexcept { return m_TownX; }
    double TownMinZ() const noexcept { return m_TownZ; }
    double TownSize() const noexcept { return 256; }
    double RoadX(int i) const noexcept { return m_TownX + 32 + 64 * i; } // north-south roads
    double RoadZ(int j) const noexcept { return m_TownZ + 32 + 64 * j; } // east-west roads
    double HighwayZ() const noexcept { return RoadZ(1); }                // east-west highway
    double HighwayX() const noexcept { return RoadX(2); }                // north-south highway
    double TownLevel() const noexcept { return m_TownLevel; }
    bool InTown(double x, double z, double margin = 0) const noexcept;
    // Distance to the nearest road centreline and that road's half width.
    double RoadDistance(double x, double z, double *halfWidth = nullptr) const;

  private:
    double Hills(double x, double z) const;
    int m_Width, m_Depth;
    double m_TownX, m_TownZ, m_TownLevel;
};
} // namespace OpenWorld
