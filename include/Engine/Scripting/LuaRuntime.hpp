#pragma once
#include "Engine/Assets/AssetManager.hpp"
#include "Engine/Audio/AudioSystem.hpp"
#include "Engine/Input/ActionMap.hpp"
#include "Engine/Physics3D/World.hpp"
#include "Engine/Scene/Scene.hpp"
#include <memory>
#include <string>
namespace Engine::Scripting {
struct ScriptLimits {
    std::size_t memoryBytes = 4u * 1024u * 1024u, maxSourceBytes = 256u * 1024u,
                maxAssetReadBytes = 65536;
    std::uint64_t instructionsPerCall = 100000;
    std::size_t maxEntities = 256, maxVoices = 32;
};
struct ScriptHost {
    Scene::Scene *scene = nullptr;
    const ActionFrame *input = nullptr;
    Audio::AudioSystem *audio = nullptr;
    Physics3D::World *physics = nullptr;
    Assets::AssetManager *assets = nullptr;
};
// Owner/main-thread only. Every VM invocation is protected and budgeted.
// Host borrows must outlive the runtime; created entities/voices belong to it.
class LuaRuntime {
  public:
    explicit LuaRuntime(ScriptHost host, ScriptLimits limits = {});
    ~LuaRuntime();
    LuaRuntime(const LuaRuntime &) = delete;
    LuaRuntime &operator=(const LuaRuntime &) = delete;
    // Execute a fresh staging VM, publishing it only on success. Staging cannot
    // mutate host state; put world changes in update(dt), not top-level code.
    bool Load(std::string source, std::string &error);
    bool LoadAsset(const std::string &relative, std::string &error);
    bool ReloadIfChanged(std::string &error);
    bool Update(float delta, std::string &error);
    bool GetNumber(const std::string &name, double &out) const;
    std::size_t GetMemoryBytes() const;
    std::uint64_t GetReloadCount() const;

  private:
    struct Impl;
    std::unique_ptr<Impl> m_Impl;
};
} // namespace Engine::Scripting
