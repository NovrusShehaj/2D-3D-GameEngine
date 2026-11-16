// Components.hpp
//
// P09: Gate-A 2D components. Runtime rendering resolves texture/map paths
// through AssetManager; the scene stores paths so it remains serializable.
#pragma once

#include "Engine/Math/Rect.hpp"
#include "Engine/Math/Vec2.hpp"
#include "Engine/Render/RenderTypes.hpp"

#include <string>

namespace Engine::Scene {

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
