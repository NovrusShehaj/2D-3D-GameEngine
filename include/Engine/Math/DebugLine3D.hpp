#pragma once
#include "Vec3.hpp"
namespace Engine {
struct DebugLine3D {
    Vec3 from, to;
    Vec3 color{0, 1, 0};
};
} // namespace Engine
