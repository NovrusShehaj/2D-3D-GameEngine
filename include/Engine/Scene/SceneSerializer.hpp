// SceneSerializer.hpp
//
// P09: versioned, deterministic JSON scene format. Version 1 remains the 2D
// format; version 2 adds 3D transforms/parent links; version 3 adds persistent
// entity IDs, ID-based references and ID-based parent links (ENG-P2-003). All
// three are readable; newer versions fail clearly and are never downgraded.
//
// ENG-P0-004 (F03): Load is transactional. The document is decoded and
// validated into staged storage first: `entities` must be an array of objects,
// every entity (including one with no components) is created, only the known
// component keys and fields are accepted, numbers must be finite and
// representable (integers for layer/order), and absent fields keep their
// defaults. Only when the whole document is valid are the staged entities and
// components exchanged into `scene`; its systems and event subscriptions are
// kept. On any failure `scene` is left exactly as it was and `error` names the
// first offending path.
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
