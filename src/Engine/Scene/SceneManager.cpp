// SceneManager.cpp
// P09: transactional scene loads; the old scene survives a failed transition.
#include "Engine/Scene/SceneManager.hpp"

#include "Engine/Assets/AssetTypes.hpp"
#include "Engine/Scene/SceneSerializer.hpp"

#include <memory>
#include <string>

namespace Engine::Scene {

SceneManager::~SceneManager() { Unload(); }

namespace {

// ENG-P0-004: decode into a brand-new scene; the caller swaps it in only when
// this succeeds, so a failed load or transition keeps the active scene, its
// systems, and its event handlers.
std::unique_ptr<Scene> Decode(Assets::AssetManager &assets, std::string_view path,
                              std::string &error) {
    auto handle = assets.Load<Assets::TextAsset>(path);
    auto *text = assets.Get(handle);
    std::unique_ptr<Scene> scene;
    if (text == nullptr) {
        error = "could not load scene file";
    } else if (text->IsPlaceholder()) {
        error = text->GetError().empty() ? "scene file is unavailable" : text->GetError();
    } else {
        auto staged = std::make_unique<Scene>();
        if (SceneSerializer::Load(text->GetText(), *staged, error)) {
            scene = std::move(staged);
        }
    }
    assets.Release(handle);
    return scene;
}

} // namespace

bool SceneManager::Load(Assets::AssetManager &assets, std::string_view path, std::string &error) {
    return Transition(assets, path, error);
}

bool SceneManager::Transition(Assets::AssetManager &assets, std::string_view path,
                              std::string &error) {
    std::unique_ptr<Scene> scene = Decode(assets, path, error);
    if (!scene) {
        return false;
    }
    m_Active = std::move(scene);
    return true;
}

void SceneManager::Unload() noexcept { m_Active.reset(); }

} // namespace Engine::Scene
