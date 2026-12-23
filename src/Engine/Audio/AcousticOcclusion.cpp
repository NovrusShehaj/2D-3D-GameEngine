#include "Engine/Audio/AcousticOcclusion.hpp"
#include <cmath>
#include <stdexcept>
namespace Engine::Audio {
float RaycastOcclusion(const Physics3D::World &world, Vec3 listener, Vec3 source,
                       std::uint32_t mask, Physics3D::BodyId ignoreListener,
                       Physics3D::BodyId ignoreSource) {
    if (!IsFinite(listener) || !IsFinite(source))
        throw std::invalid_argument("invalid occlusion endpoints");
    const Vec3 path = source - listener;
    const float length = Length(path);
    if (length < .05f)
        return 0;
    const Vec3 forward = path / length;
    Vec3 side = Cross(forward, Vec3{0, 1, 0});
    if (Length(side) < 1e-3f)
        side = Cross(forward, Vec3{1, 0, 0});
    side = Normalize(side);
    const Vec3 up = Cross(side, forward);
    const Vec3 offsets[5] = {{}, side * .3f, side * -.3f, up * .3f, up * -.3f};
    int blocked = 0;
    for (const auto &offset : offsets) {
        const auto hit = world.RayCast(listener + offset, path, mask, ignoreListener);
        if (hit.body != 0 && hit.body != ignoreSource && hit.fraction < .97f)
            ++blocked;
    }
    return static_cast<float>(blocked) / 5;
}
} // namespace Engine::Audio
