// SceneManager.hpp
//
// P09: load, transition, and unload scenes through the asset cache.
#pragma once

#include "Engine/Assets/AssetManager.hpp"
#include "Engine/Scene/Scene.hpp"

#include <memory>
#include <string>
#include <string_view>

namespace Engine::Scene {

class SceneManager {
  public:
    SceneManager() = default;
    ~SceneManager();

    SceneManager(const SceneManager &) = delete;
    SceneManager &operator=(const SceneManager &) = delete;

    // Both decode the file into a new scene first and replace the active scene
    // only on success; on failure the active scene (with its systems and event
    // handlers) is untouched and `error` says why. Load is an alias kept for
    // the first scene of a session.
    bool Load(Assets::AssetManager &assets, std::string_view path, std::string &error);
    bool Transition(Assets::AssetManager &assets, std::string_view path, std::string &error);
    void Unload() noexcept;

    Scene *GetActive() noexcept { return m_Active.get(); }
    const Scene *GetActive() const noexcept { return m_Active.get(); }
    std::size_t GetEntityCount() const noexcept {
        return m_Active ? m_Active->GetEntityCount() : 0;
    }

  private:
    std::unique_ptr<Scene> m_Active;
};

} // namespace Engine::Scene
