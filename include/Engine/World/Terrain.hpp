#pragma once
#include "Engine/Render3D/Model.hpp"
#include <cstddef>
#include <vector>
namespace Engine::World {
struct TerrainTile {
    std::size_t samples = 0;
    float spacing = 1;
    std::vector<float> heights;
    void Validate() const;
    float Height(float x, float z) const;
    Render3D::MeshData Mesh(std::size_t step = 1, float skirtDepth = .5f) const;
    float Error(std::size_t step) const;
};
struct LodLevel {
    float geometricError = 0;
};
std::size_t SelectLod(const std::vector<LodLevel> &levels, float distance, float verticalFov,
                      int viewportHeight, float pixelThreshold, std::size_t previous = 0,
                      float hysteresis = .15f);
struct HierarchicalLod {
    float switchDistance = 80, hysteresis = 8;
    bool aggregate = false;
    bool Update(float distance);
};
} // namespace Engine::World
