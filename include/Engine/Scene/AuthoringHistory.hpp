#pragma once

#include "Engine/Scene/SceneSerializer.hpp"

#include <memory>
#include <vector>

namespace Engine::Scene {
// Owner-thread, bounded scene snapshot history. Stage validates on a scratch
// world; Commit is explicitly called between ticks. Resolve observers by ID
// after any successful commit, undo or redo; previous handles become stale.
class AuthoringHistory {
  public:
    explicit AuthoringHistory(Scene &scene, std::size_t capacity = 32);
    bool Stage(std::string_view json, std::string &error);
    bool Commit(std::string &error);
    void Discard() noexcept;
    bool Undo(std::string &error);
    bool Redo(std::string &error);
    std::unique_ptr<Scene> PlayCopy(std::string &error) const;

  private:
    Scene &m_Scene;
    std::size_t m_Capacity;
    std::vector<std::string> m_Undo, m_Redo;
    std::unique_ptr<Scene> m_Staged;
    std::string m_Before;
    bool Capture(std::string &json, std::string &error) const;
    bool Restore(std::vector<std::string> &from, std::vector<std::string> &to, std::string &error);
};
} // namespace Engine::Scene
