// HotReload.cpp
// P19: modification-time polling and in-place asset reload.
#include "Engine/Assets/HotReload.hpp"

#include "Engine/Core/Log.hpp"
#include "Engine/Render/Shader.hpp"
#include "Engine/Scene/AuthoringHistory.hpp"
#include "Engine/Scene/Scene.hpp"
#include "Engine/Scene/SceneSerializer.hpp"

#include <memory>
#include <stdexcept>
#include <system_error>
#include <utility>

namespace Engine::Assets {
namespace {
constexpr std::size_t kRecentEvents = 32;
}

bool HotReloader::Add(Entry entry) {
    std::error_code code;
    entry.time = std::filesystem::last_write_time(entry.file, code);
    entry.hasTime = !code;
    m_Entries.push_back(std::move(entry));
    return true;
}

void HotReloader::Record(Event event) {
    if (event.success) {
        ++m_Reloads;
    } else {
        ++m_Failures;
        Log::Warning("[hot-reload] ", event.path, ": ", event.error);
    }
    m_Recent.push_back(event);
    if (m_Recent.size() > kRecentEvents) {
        m_Recent.erase(m_Recent.begin());
    }
    m_Pending.push_back(std::move(event));
}

std::size_t HotReloader::Poll() {
    std::size_t reloaded = 0;
    for (std::size_t i = 0; i < m_Entries.size();) {
        Entry &entry = m_Entries[i];
        if (!entry.alive()) {
            m_Entries.erase(m_Entries.begin() + static_cast<std::ptrdiff_t>(i));
            continue;
        }
        std::error_code code;
        const auto time = std::filesystem::last_write_time(entry.file, code);
        if (code || (entry.hasTime && time == entry.time)) {
            ++i; // missing file (mid-save) or unchanged
            continue;
        }
        entry.time = time;
        entry.hasTime = true;
        Event event;
        event.path = entry.path;
        event.success = entry.reload(event.error);
        if (event.success && entry.notify) {
            try {
                entry.notify();
            } catch (const std::exception &exception) {
                event.success = false;
                event.error = std::string("reload callback failed: ") + exception.what();
            } catch (...) {
                event.success = false;
                event.error = "reload callback failed";
            }
        }
        if (event.success) {
            ++reloaded;
        }
        Record(std::move(event));
        ++i;
    }
    return reloaded;
}

std::vector<HotReloader::Event> HotReloader::TakeEvents() {
    std::vector<Event> events;
    events.swap(m_Pending);
    return events;
}

bool WatchShader(HotReloader &reloader, AssetManager &assets, AssetHandle<TextAsset> vertex,
                 AssetHandle<TextAsset> fragment, Render::Shader &shader,
                 std::function<void(bool ok, const std::string &error)> onResult) {
    auto compile = std::make_shared<std::function<bool()>>();
    *compile = [&assets, vertex, fragment, &shader, onResult]() {
        const TextAsset *vertexText = assets.Get(vertex);
        const TextAsset *fragmentText = assets.Get(fragment);
        std::string error;
        bool ok = false;
        if (vertexText == nullptr || fragmentText == nullptr) {
            error = "shader source handle is stale";
        } else if (vertexText->IsPlaceholder() || fragmentText->IsPlaceholder()) {
            error = "shader source could not be read";
        } else {
            Render::Shader candidate;
            ok = candidate.Create(vertexText->GetText(), fragmentText->GetText());
            if (ok) {
                shader = std::move(candidate); // releases the previous program
            } else {
                error = candidate.GetError();
                Log::Warning("[hot-reload] shader compile failed; keeping the previous program: ",
                             error);
            }
        }
        if (onResult) {
            onResult(ok, error);
        }
        if (!ok) {
            // Surfaces as a failed reload event; the previous program stays bound.
            throw std::runtime_error(error);
        }
        return ok;
    };
    bool first = false;
    try {
        first = (*compile)();
    } catch (const std::exception &) {
        first = false;
    }
    const auto onChange = [compile](const TextAsset &) { (*compile)(); };
    reloader.Watch(vertex, std::function<void(const TextAsset &)>(onChange));
    reloader.Watch(fragment, std::function<void(const TextAsset &)>(onChange));
    return first;
}

bool WatchScene(HotReloader &reloader, AssetManager &assets, AssetHandle<TextAsset> source,
                Scene::Scene &scene,
                std::function<void(bool ok, const std::string &error)> onResult) {
    if (assets.Get(source) == nullptr) {
        return false;
    }
    const auto onChange = [&scene, onResult](const TextAsset &text) {
        std::string error;
        Scene::Scene scratch;
        bool ok = Scene::SceneSerializer::Load(text.GetText(), scratch, error);
        if (ok) {
            ok = Scene::SceneSerializer::Load(text.GetText(), scene, error);
        }
        if (onResult) {
            onResult(ok, error);
        }
        if (!ok) {
            throw std::runtime_error("scene: " + error);
        }
    };
    return reloader.Watch(source, std::function<void(const TextAsset &)>(onChange));
}

bool WatchStagedScene(HotReloader &reloader, AssetManager &assets, AssetHandle<TextAsset> source,
                      Scene::AuthoringHistory &history) {
    if (assets.Get(source) == nullptr)
        return false;
    return reloader.Watch(source,
                          std::function<void(const TextAsset &)>([&history](const TextAsset &text) {
                              std::string error;
                              if (!history.Stage(text.GetText(), error))
                                  throw std::runtime_error("scene: " + error);
                          }));
}

} // namespace Engine::Assets
