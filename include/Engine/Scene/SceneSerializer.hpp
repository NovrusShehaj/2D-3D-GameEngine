// SceneSerializer.hpp
//
// P09: versioned, deterministic JSON scene format. Version 1 remains the 2D
// format; version 2 adds 3D transforms/parent links. Both are readable; newer versions fail clearly
// and are never silently downgraded.
// Load validates the document before modifying the scene, so a document
// validation failure leaves the caller's existing entities and components untouched.
#pragma once

#include "Engine/Scene/Scene.hpp"

#include <string>
#include <string_view>

namespace Engine::Scene {

class SceneSerializer {
  public:
    static bool Load(std::string_view json, Scene &scene, std::string &error);
    static bool Save(const Scene &scene, std::string &json, std::string &error);
};

} // namespace Engine::Scene
