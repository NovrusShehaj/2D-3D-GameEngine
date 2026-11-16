// SceneManager.cpp
// P09: transactional scene loads; the old scene survives a failed transition.
#include "Engine/Scene/SceneManager.hpp"

#include "Engine/Assets/AssetTypes.hpp"
#include "Engine/Scene/SceneSerializer.hpp"

#include <memory>
#include <string>

namespace Engine::Scene {

SceneManager::~SceneManager() { Unload(); }

bool SceneManager::Load(Assets::AssetManager &assets, std::string_view path, std::string &error) {
    auto handle = assets.Load<Assets::TextAsset>(path);
    auto *text = assets.Get(handle);
    if (text == nullptr) {
        error = "could not load scene file";
        assets.Release(handle);
        return false;
    }
    if (text->IsPlaceholder()) {
        error = text->GetError().empty() ? "scene file is unavailable" : text->GetError();
        assets.Release(handle);
        return false;
    }

    auto scene = std::make_unique<Scene>();
    if (!SceneSerializer::Load(text->GetText(), *scene, error)) {
        assets.Release(handle);
        return false;
    }
    assets.Release(handle);
    m_Active = std::move(scene);
    return true;
}

bool SceneManager::Transition(Assets::AssetManager &assets, std::string_view path,
                              std::string &error) {
    auto handle = assets.Load<Assets::TextAsset>(path);
    auto *text = assets.Get(handle);
    if (text == nullptr) {
        error = "could not load scene file";
        assets.Release(handle);
        return false;
    }
    if (text->IsPlaceholder()) {
        error = text->GetError().empty() ? "scene file is unavailable" : text->GetError();
        assets.Release(handle);
        return false;
    }

    auto scene = std::make_unique<Scene>();
    if (!SceneSerializer::Load(text->GetText(), *scene, error)) {
        assets.Release(handle);
        return false;
    }
    assets.Release(handle);
    m_Active = std::move(scene);
    return true;
}

void SceneManager::Unload() noexcept { m_Active.reset(); }

} // namespace Engine::Scene
