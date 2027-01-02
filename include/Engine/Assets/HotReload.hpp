// HotReload.hpp
//
// P19: development-time hot reload. HotReloader watches assets loaded through
// an AssetManager and reloads them in place (AssetManager::Reload) when their
// source file's modification time changes.
//
// Contract:
//  * Main-thread only. Poll() is cheap enough to call every frame or every few
//    frames; it stats each watched file once.
//  * A changed file is reloaded in place: handles and pointers stay valid. If
//    the reload fails (for example an editor has written half a file), the
//    asset keeps its previous content, a failure event is recorded, and the
//    next modification is tried again.
//  * Callbacks run inside Poll() after a successful reload and receive the
//    updated asset. A callback exception is caught and recorded as a failure.
//  * Entries whose handle has gone stale (released/unloaded asset) are dropped
//    automatically. The reloader holds no asset references of its own.
//  * WatchShader recompiles a program from two text assets when either source
//    changes. A program that fails to compile or link is discarded and the
//    previous program stays in use.
#pragma once

#include "AssetManager.hpp"

#include <cstddef>
#include <cstdint>
#include <filesystem>
#include <functional>
#include <string>
#include <vector>

namespace Engine::Render {
class Shader;
}
namespace Engine::Scene {
class Scene;
class AuthoringHistory;
} // namespace Engine::Scene

namespace Engine::Assets {

namespace Detail {
template <typename T> struct NonDeduced {
    using Type = T;
};
} // namespace Detail

class HotReloader {
  public:
    struct Event {
        std::string path; // asset-relative path
        bool success = false;
        std::string error;
    };

    explicit HotReloader(AssetManager &assets) : m_Assets(&assets) {}

    HotReloader(const HotReloader &) = delete;
    HotReloader &operator=(const HotReloader &) = delete;

    // Starts watching a loaded (non-stale) asset. Watching the same handle
    // twice adds a second callback. Returns false for a stale handle or a file
    // outside the asset root.
    template <typename T>
    bool Watch(AssetHandle<T> handle,
               std::function<void(const typename Detail::NonDeduced<T>::Type &)> onReloaded = {}) {
        AssetManager *assets = m_Assets;
        Entry entry;
        entry.file = assets->GetSourceFile(handle);
        if (entry.file.empty() || assets->Get(handle) == nullptr) {
            return false;
        }
        entry.path = assets->Get(handle)->GetSourcePath();
        entry.reload = [assets, handle](std::string &error) {
            return assets->Reload(handle, error);
        };
        entry.alive = [assets, handle] { return assets->Get(handle) != nullptr; };
        if (onReloaded) {
            entry.notify = [assets, handle, callback = std::move(onReloaded)] {
                if (const T *asset = assets->Get(handle)) {
                    callback(*asset);
                }
            };
        }
        return Add(std::move(entry));
    }

    // Checks every watched file and reloads changed ones. Returns the number
    // of successful reloads in this call.
    std::size_t Poll();

    std::vector<Event> TakeEvents();
    const std::vector<Event> &GetRecentEvents() const noexcept { return m_Recent; }
    std::size_t GetWatchCount() const noexcept { return m_Entries.size(); }
    std::uint64_t GetReloadCount() const noexcept { return m_Reloads; }
    std::uint64_t GetFailureCount() const noexcept { return m_Failures; }
    void Clear() noexcept { m_Entries.clear(); }

  private:
    struct Entry {
        std::filesystem::path file;
        std::string path;
        std::filesystem::file_time_type time{};
        bool hasTime = false;
        std::function<bool(std::string &)> reload;
        std::function<bool()> alive;
        std::function<void()> notify;
    };

    bool Add(Entry entry);
    void Record(Event event);

    AssetManager *m_Assets;
    std::vector<Entry> m_Entries;
    std::vector<Event> m_Pending;
    std::vector<Event> m_Recent; // last 32 events, oldest first
    std::uint64_t m_Reloads = 0;
    std::uint64_t m_Failures = 0;
};

// Keeps `shader` compiled from two text assets, recompiling on change. The
// shader is compiled immediately; returns false if that first compile fails
// (the watch is still installed so a fixed file recovers). `onResult` (optional)
// receives every compile outcome. `shader` must outlive the watch.
bool WatchShader(HotReloader &reloader, AssetManager &assets, AssetHandle<TextAsset> vertex,
                 AssetHandle<TextAsset> fragment, Render::Shader &shader,
                 std::function<void(bool ok, const std::string &error)> onResult = {});

// Keeps `scene` loaded from a scene JSON text asset. On change the new text is
// validated into a scratch scene first; only a valid file replaces the live
// scene, exactly like SceneSerializer::Load (entities and components are
// replaced; systems and event subscriptions are preserved). An invalid file
// leaves the live scene untouched and records a failed reload. `onResult`
// (optional) runs after every attempt; on success it is where the game
// re-resolves entities by tag. `scene` must outlive the watch. The initial
// load is the caller's job.
bool WatchScene(HotReloader &reloader, AssetManager &assets, AssetHandle<TextAsset> source,
                Scene::Scene &scene,
                std::function<void(bool ok, const std::string &error)> onResult = {});

// Stages a valid scene for explicit AuthoringHistory::Commit at a tick boundary.
// The history must outlive the watch; a failed reload discards previous staging.
bool WatchStagedScene(HotReloader &reloader, AssetManager &assets, AssetHandle<TextAsset> source,
                      Scene::AuthoringHistory &history);

} // namespace Engine::Assets
