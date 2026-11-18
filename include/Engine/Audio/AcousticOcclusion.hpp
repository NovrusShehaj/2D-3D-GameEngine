#pragma once
#include "Engine/Physics3D/World.hpp"
// P24: geometric sound occlusion for AudioSystem::SetOcclusion. Five parallel
// rays (the listener-source line plus four 0.3 m offsets) are cast through the
// physics world; the result is the blocked fraction in [0, 1]. Hits within the
// last 3% of the path (the emitter's own geometry) do not count.
namespace Engine::Audio {
float RaycastOcclusion(const Physics3D::World &world, Vec3 listener, Vec3 source,
                       std::uint32_t mask = ~0u, Physics3D::BodyId ignoreListener = 0,
                       Physics3D::BodyId ignoreSource = 0);
} // namespace Engine::Audio
