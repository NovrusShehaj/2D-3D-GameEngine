#pragma once
#include "Engine/Render3D/Model.hpp"
namespace Engine::Render3D::Detail {
inline void ValidateMaterial(const Material &m) {
    const float unit[] = {m.baseColor.r, m.baseColor.g, m.baseColor.b,      m.baseColor.a,
                          m.metallic,    m.roughness,   m.occlusionStrength};
    for (float v : unit)
        if (!std::isfinite(v) || v < 0 || v > 1)
            throw std::invalid_argument("material factor outside [0,1]");
    if (!IsFinite(m.emissive) || m.emissive.x < 0 || m.emissive.y < 0 || m.emissive.z < 0 ||
        !std::isfinite(m.normalScale) || m.normalScale < 0 || !std::isfinite(m.alphaCutoff) ||
        m.alphaCutoff < 0 || static_cast<int>(m.alphaMode) < 0 || static_cast<int>(m.alphaMode) > 2)
        throw std::invalid_argument("invalid material");
    for (const auto &v : m.textures)
        if (!std::isfinite(v.offset.x) || !std::isfinite(v.offset.y) || !std::isfinite(v.scale.x) ||
            !std::isfinite(v.scale.y) || !std::isfinite(v.rotation) || v.texCoord < 0 ||
            v.texCoord > 1 || v.image < -1)
            throw std::invalid_argument("invalid texture view");
}
} // namespace Engine::Render3D::Detail
