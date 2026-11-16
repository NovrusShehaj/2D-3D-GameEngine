// Components.hpp
//
// P09: Gate-A 2D components. Runtime rendering resolves texture/map paths
// through AssetManager; the scene stores paths so it remains serializable.
#pragma once

#include "Engine/Math/Rect.hpp"
#include "Engine/Math/Vec2.hpp"
#include "Engine/Render/RenderTypes.hpp"

#include "Engine/Math/Math3D.hpp"
#include "Entity.hpp"
#include <string>

namespace Engine::Scene {

struct Transform3D {
    Vec3 position;
    Quaternion rotation;
    Vec3 scale{1, 1, 1};
    Mat4 LocalMatrix() const { return TRS(position, rotation, scale); }
};
struct Hierarchy {
    Entity parent;
};

struct Transform2D {
    Vec2 position;
    Vec2 scale{1.0f, 1.0f};
    float rotation = 0.0f;
};

struct Sprite {
    std::string texture;
    Rect source;
    Render::Color tint;
    int layer = 0;
    int order = 0;
    bool flipX = false;
    bool flipY = false;
};

struct TilemapRef {
    std::string map;
};

struct Camera {
    Vec2 position;
    float zoom = 1.0f;
    bool primary = true;
};

struct Tag {
    std::string name;
};

} // namespace Engine::Scene
