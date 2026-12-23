#pragma once
#include "Engine/Math/Math3D.hpp"
#include <cstdint>
#include <vector>
// P24 CPU occlusion culling. Occluders are oriented boxes that must lie inside
// the visible geometry (e.g. a building's wall volume without its roof). Each
// box face is rasterised into a small depth buffer only where it fully covers
// a texel, at the face's farthest depth, so the buffer never claims more
// occlusion than the geometry provides. Occludees test their world bounds
// against a max-depth pyramid. Deterministic and GPU-free (ADR 0011).
namespace Engine::Render3D {
struct OcclusionStatistics {
    std::uint64_t occluders = 0, skippedOccluders = 0, tests = 0, culled = 0;
};
class OcclusionBuffer {
  public:
    explicit OcclusionBuffer(int width = 256, int height = 128);
    void Begin(const Mat4 &viewProjection);
    // Box `local` transformed by `transform` (affine). Skipped when it crosses
    // the near plane (conservative).
    void AddOccluder(const Bounds3D &local, const Mat4 &transform);
    void Finish(); // builds the max-depth pyramid; implicit on the first test
    bool IsVisible(const Bounds3D &world);
    const OcclusionStatistics &GetStatistics() const noexcept { return m_Stats; }
    int GetWidth() const noexcept { return m_Width; }
    int GetHeight() const noexcept { return m_Height; }
    float DepthAt(int x, int y) const; // level 0, NDC depth in [0, 1]

  private:
    int m_Width, m_Height;
    Mat4 m_ViewProjection;
    std::vector<std::vector<float>> m_Levels;
    std::vector<std::pair<int, int>> m_Sizes;
    bool m_Finished = false;
    OcclusionStatistics m_Stats;
};
} // namespace Engine::Render3D
