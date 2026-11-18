#pragma once
#include "Camera3D.hpp"
#include <cstdint>
#include <vector>
// P24 clustered forward lighting: lights are binned on the CPU into view-space
// froxels (screen tiles x exponential depth slices) and uploaded as buffer
// textures, because OpenGL 3.3 has no compute shaders or storage buffers
// (ADR 0011). Assignment is conservative: a light is listed in every cluster
// its bounding sphere may touch; clusters keep at most maxLightsPerCluster
// lights in submission order and count the remainder as overflow.
namespace Engine::Render3D {
struct Lighting;
struct ClusterConfig {
    int tilesX = 16, tilesY = 9, slices = 24;
    int maxLightsPerCluster = 64;
};
struct PackedLight {
    Vec3 position;
    float range = 1;
    Vec3 color;     // premultiplied by intensity
    float spot = 0; // 0 point, 1 spot
    Vec3 direction{0, -1, 0};
    float cosInner = 1, cosOuter = 0;
    int shadowLayer = -1; // spot shadow-map layer or -1
};
struct LightClusters {
    ClusterConfig config;
    float nearPlane = .1f, farPlane = 100;
    std::vector<PackedLight> lights;
    std::vector<std::uint32_t> offsets, counts, indices; // per cluster / flattened lists
    std::uint32_t maxPerCluster = 0;
    std::uint64_t overflow = 0, references = 0;
    std::size_t ClusterCount() const {
        return static_cast<std::size_t>(config.tilesX) * static_cast<std::size_t>(config.tilesY) *
               static_cast<std::size_t>(config.slices);
    }
    // Cluster containing a world-space point seen by camera (-1 if outside).
    int ClusterOf(const Camera3D &camera, Vec3 world) const;
};
// Shadowed spots: the first four spots with shadow=true get layers 0..3.
LightClusters BuildLightClusters(const Camera3D &camera, const Lighting &lighting,
                                 ClusterConfig config = {});
} // namespace Engine::Render3D
