// DevToolsCoreTest.cpp
// P19: engine-side developer-tool foundations that ship in every build: the
// CPU scope profiler, the in-memory log history, in-place asset reload and
// the hot reloader (text, JSON, scene). GPU reload is covered by
// tests/hotreload/HotReloadGraphicsTests.cpp; the ImGui layer by tests/devui/.
#include "Engine/Assets/HotReload.hpp"
#include "Engine/Core/Log.hpp"
#include "Engine/Core/LogHistory.hpp"
#include "Engine/Core/Profiler.hpp"
#include "Engine/Scene/Scene.hpp"
#include "Engine/Scene/SceneSerializer.hpp"
#include "TestFramework.hpp"

#include <chrono>
#include <cstdint>
#include <filesystem>
#include <fstream>
#include <string>
#include <string_view>
#include <system_error>
#include <thread>
#include <vector>

namespace {

class TempDirectory {
  public:
    TempDirectory() {
        static std::uint64_t sequence = 0;
        const auto stamp = std::chrono::steady_clock::now().time_since_epoch().count();
        m_Path =
            std::filesystem::temp_directory_path() /
            ("gameengine-hotreload-" + std::to_string(stamp) + '-' + std::to_string(sequence++));
        std::error_code error;
        std::filesystem::create_directories(m_Path, error);
    }
    ~TempDirectory() {
        std::error_code error;
        std::filesystem::remove_all(m_Path, error);
    }
    const std::filesystem::path &Get() const noexcept { return m_Path; }

  private:
    std::filesystem::path m_Path;
};

// Writes the file and moves its modification time forward, so the change is
// visible regardless of the filesystem's timestamp resolution.
bool Rewrite(const std::filesystem::path &path, std::string_view contents) {
    std::error_code error;
    const bool existed = std::filesystem::exists(path, error);
    const auto previous =
        existed ? std::filesystem::last_write_time(path, error) : std::filesystem::file_time_type{};
    {
        std::ofstream output(path, std::ios::binary | std::ios::trunc);
        if (!output) {
            return false;
        }
        output.write(contents.data(), static_cast<std::streamsize>(contents.size()));
        if (!output) {
            return false;
        }
    }
    if (existed) {
        std::filesystem::last_write_time(path, previous + std::chrono::seconds(2), error);
    }
    return !error;
}

void SpinFor(std::chrono::microseconds duration) {
    const auto end = std::chrono::steady_clock::now() + duration;
    while (std::chrono::steady_clock::now() < end) {
    }
}

const Engine::Profiler::ScopeStats *FindScope(const Engine::Profiler::FrameProfile &frame,
                                              std::string_view name) {
    for (std::size_t i = 0; i < frame.count; ++i) {
        if (frame.scopes[i].name != nullptr && name == frame.scopes[i].name) {
            return &frame.scopes[i];
        }
    }
    return nullptr;
}

std::string SceneJson(const std::string &tag, float x) {
    Engine::Scene::Scene scene;
    const auto entity = scene.CreateEntity();
    scene.Add(entity, Engine::Scene::Tag{tag});
    Engine::Scene::Transform3D transform;
    transform.position = {x, 1.0f, 0.0f};
    scene.Add(entity, transform);
    std::string json;
    std::string error;
    Engine::Scene::SceneSerializer::Save(scene, json, error);
    return json;
}

} // namespace

ENGINE_TEST(profiler, nested_scopes_publish_on_next_frame) {
    using namespace Engine;
    Profiler::Reset();
    Profiler::SetEnabled(true);
    Profiler::BeginFrame();
    {
        ENGINE_PROFILE_SCOPE("Outer");
        SpinFor(std::chrono::microseconds(300));
        for (int i = 0; i < 3; ++i) {
            ENGINE_PROFILE_SCOPE("Inner");
            SpinFor(std::chrono::microseconds(50));
        }
    }
    CHECK(Profiler::GetLastFrame().count == 0); // not published until the next frame
    Profiler::BeginFrame();
    const Profiler::FrameProfile &frame = Profiler::GetLastFrame();
    REQUIRE(frame.count == 2);
    const auto *outer = FindScope(frame, "Outer");
    const auto *inner = FindScope(frame, "Inner");
    REQUIRE(outer != nullptr);
    REQUIRE(inner != nullptr);
    CHECK(outer->calls == 1);
    CHECK(outer->depth == 0);
    CHECK(inner->calls == 3);
    CHECK(inner->depth == 1);
    CHECK(outer->milliseconds >= inner->milliseconds); // inclusive timing
    CHECK(inner->milliseconds >= 0.15);
    CHECK(frame.frameMilliseconds >= outer->milliseconds);
    CHECK(frame.frameIndex == 1);
    Profiler::Reset();
}

ENGINE_TEST(profiler, capacity_drops_and_disable_is_noop) {
    using namespace Engine;
    Profiler::Reset();
    Profiler::BeginFrame();
    static char names[Profiler::kMaxScopes + 5][8];
    for (std::size_t i = 0; i < Profiler::kMaxScopes + 5; ++i) {
        names[i][0] = 's';
        names[i][1] = static_cast<char>('0' + static_cast<int>(i % 10));
        names[i][2] = '\0';
        Profiler::Scope scope(names[i]);
    }
    CHECK(Profiler::GetDroppedScopes() == 5);
    Profiler::BeginFrame();
    CHECK(Profiler::GetLastFrame().count == Profiler::kMaxScopes);

    Profiler::SetEnabled(false);
    { ENGINE_PROFILE_SCOPE("Disabled"); }
    Profiler::BeginFrame();
    CHECK(Profiler::GetLastFrame().count == 0);
    Profiler::SetEnabled(true);

    // A scope still open when the frame ends adds nothing to the new frame.
    Profiler::BeginFrame();
    {
        ENGINE_PROFILE_SCOPE("Spanning");
        Profiler::BeginFrame();
        { ENGINE_PROFILE_SCOPE("Fresh"); }
    }
    Profiler::BeginFrame();
    const auto *fresh = FindScope(Profiler::GetLastFrame(), "Fresh");
    REQUIRE(fresh != nullptr);
    CHECK(fresh->depth == 0);
    CHECK(fresh->calls == 1);
    Profiler::Reset();
}

ENGINE_TEST(log_history, bounded_counts_and_sink_restore) {
    using namespace Engine;
    const Log::Level previous = Log::GetLevel();
    Log::SetLevel(Log::Level::Trace);
    {
        Log::History history(3);
        history.Attach();
        CHECK(history.IsAttached());
        Log::Info("first");
        Log::Warning("second ", 2);
        Log::Error("third");
        Log::Info("fourth");
        const auto entries = history.Snapshot();
        REQUIRE(entries.size() == 3);
        CHECK(entries.front().text == "second 2");
        CHECK(entries.front().level == Log::Level::Warning);
        CHECK(entries.back().text == "fourth");
        CHECK(entries.back().sequence == 4);
        CHECK(history.GetDropped() == 1);
        CHECK(history.GetCount(Log::Level::Info) == 2);
        CHECK(history.GetCount(Log::Level::Error) == 1);
        history.Detach();
        Log::Info("after detach");
        CHECK(history.Snapshot().size() == 3);
        history.Clear();
        CHECK(history.Snapshot().empty());
        CHECK(history.GetDropped() == 0);
    }
    {
        // Concurrent appends are serialized.
        Log::History history(10000);
        std::vector<std::thread> threads;
        for (int t = 0; t < 4; ++t) {
            threads.emplace_back([&history] {
                for (int i = 0; i < 500; ++i) {
                    history.Append(Log::Level::Debug, "line");
                }
            });
        }
        for (auto &thread : threads) {
            thread.join();
        }
        CHECK(history.Snapshot().size() == 2000);
        CHECK(history.GetCount(Log::Level::Debug) == 2000);
    }
    REQUIRE_THROWS_AS(Log::History(0), std::invalid_argument);
    CHECK(std::string(Log::ToString(Log::Level::Warning)) == "warning");
    Log::SetLevel(previous);
}

ENGINE_TEST(hot_reload, text_and_json_reload_in_place) {
    using namespace Engine::Assets;
    TempDirectory temporary;
    REQUIRE(Rewrite(temporary.Get() / "note.txt", "version one"));
    REQUIRE(Rewrite(temporary.Get() / "config.json", R"({"speed": 2})"));
    AssetManager assets(nullptr, temporary.Get());
    const auto text = assets.Load<TextAsset>("note.txt");
    const auto json = assets.Load<JsonAsset>("config.json");
    const TextAsset *textAsset = assets.Get(text);
    const JsonAsset *jsonAsset = assets.Get(json);
    REQUIRE(textAsset != nullptr);
    REQUIRE(jsonAsset != nullptr);
    CHECK(assets.GetSourceFile(text) ==
          std::filesystem::weakly_canonical(temporary.Get() / "note.txt"));

    HotReloader reloader(assets);
    int textCallbacks = 0;
    std::string seen;
    CHECK(reloader.Watch(text, [&](const TextAsset &asset) {
        ++textCallbacks;
        seen = asset.GetText();
    }));
    CHECK(reloader.Watch(json));
    CHECK(reloader.GetWatchCount() == 2);
    CHECK(reloader.Poll() == 0); // nothing changed yet

    REQUIRE(Rewrite(temporary.Get() / "note.txt", "version two"));
    REQUIRE(Rewrite(temporary.Get() / "config.json", R"({"speed": 5})"));
    CHECK(reloader.Poll() == 2);
    CHECK(assets.Get(text) == textAsset); // same object, new content
    CHECK(textAsset->GetText() == "version two");
    CHECK(seen == "version two");
    CHECK(textCallbacks == 1);
    CHECK(jsonAsset->GetNumber("speed") == 5.0);
    CHECK(assets.GetLiveAssetCount() == 2);
    CHECK(assets.GetReferenceCount(text) == 1); // reload takes no extra reference
    CHECK(reloader.Poll() == 0);

    // Malformed JSON keeps the previous document and is reported.
    REQUIRE(Rewrite(temporary.Get() / "config.json", R"({"speed": )"));
    CHECK(reloader.Poll() == 0);
    CHECK(jsonAsset->GetNumber("speed") == 5.0);
    CHECK(!jsonAsset->IsPlaceholder());
    const auto events = reloader.TakeEvents();
    REQUIRE(!events.empty());
    CHECK(!events.back().success);
    CHECK(events.back().path == "config.json");
    CHECK(events.back().error.find("JSON") != std::string::npos);
    CHECK(reloader.GetFailureCount() == 1);
    // The next valid write recovers.
    REQUIRE(Rewrite(temporary.Get() / "config.json", R"({"speed": 7})"));
    CHECK(reloader.Poll() == 1);
    CHECK(jsonAsset->GetNumber("speed") == 7.0);

    // A missing file (mid-save) is skipped, not treated as a failure.
    std::filesystem::remove(temporary.Get() / "note.txt");
    CHECK(reloader.Poll() == 0);
    CHECK(textAsset->GetText() == "version two");
    CHECK(reloader.GetFailureCount() == 1);

    // Releasing the asset drops the watch; the reloader holds no reference.
    CHECK(assets.Release(text));
    CHECK(assets.Get(text) == nullptr);
    reloader.Poll();
    CHECK(reloader.GetWatchCount() == 1);

    std::string error;
    CHECK(!assets.Reload(text, error));
    CHECK(!error.empty());
}

ENGINE_TEST(hot_reload, placeholder_recovers_and_callbacks_are_isolated) {
    using namespace Engine::Assets;
    TempDirectory temporary;
    AssetManager assets(nullptr, temporary.Get());
    const auto text = assets.Load<TextAsset>("later.txt"); // missing → placeholder
    REQUIRE(assets.Get(text) != nullptr);
    CHECK(assets.Get(text)->IsPlaceholder());
    HotReloader reloader(assets);
    CHECK(reloader.Watch(text, [](const TextAsset &) { throw std::runtime_error("boom"); }));
    REQUIRE(Rewrite(temporary.Get() / "later.txt", "arrived"));
    CHECK(reloader.Poll() == 0); // reload worked, the callback failure is recorded
    CHECK(!assets.Get(text)->IsPlaceholder());
    CHECK(assets.Get(text)->GetText() == "arrived");
    const auto events = reloader.TakeEvents();
    REQUIRE(events.size() == 1);
    CHECK(!events[0].success);
    CHECK(events[0].error.find("boom") != std::string::npos);

    // Without a render device a texture cannot be reloaded and stays a placeholder.
    const auto texture = assets.Load<TextureAsset>("missing.png");
    std::string error;
    CHECK(!assets.Reload(texture, error));
    CHECK(assets.Get(texture)->IsPlaceholder());

    // Stale handles and path escapes cannot be watched.
    CHECK(!reloader.Watch(AssetHandle<TextAsset>{}));
    const auto escaped = assets.Load<TextAsset>("../outside.txt");
    CHECK(!reloader.Watch(escaped));
}

ENGINE_TEST(hot_reload, scene_reload_validates_before_replacing) {
    using namespace Engine;
    TempDirectory temporary;
    REQUIRE(Rewrite(temporary.Get() / "level.scene.json", SceneJson("crate", 1.0f)));
    Assets::AssetManager assets(nullptr, temporary.Get());
    const auto source = assets.Load<Assets::TextAsset>("level.scene.json");
    Scene::Scene scene;
    std::string error;
    REQUIRE(Scene::SceneSerializer::Load(assets.Get(source)->GetText(), scene, error));
    int systemRuns = 0;
    const auto registerSystems = [&] {
        scene.AddSystem(Scene::Scene::SystemPhase::Update,
                        [&](Scene::Scene &, float) { ++systemRuns; });
    };
    registerSystems();

    Assets::HotReloader reloader(assets);
    std::vector<bool> results;
    REQUIRE(Assets::WatchScene(reloader, assets, source, scene, [&](bool ok, const std::string &) {
        results.push_back(ok);
        if (ok) {
            registerSystems(); // a reload is a fresh load
        }
    }));

    const auto positionOf = [&scene](const std::string &tag) {
        for (const auto entity : scene.GetEntities()) {
            const auto *name = scene.Get<Scene::Tag>(entity);
            const auto *transform = scene.Get<Scene::Transform3D>(entity);
            if (name != nullptr && transform != nullptr && name->name == tag) {
                return transform->position.x;
            }
        }
        return -1000.0f;
    };
    CHECK(positionOf("crate") == 1.0f);

    REQUIRE(Rewrite(temporary.Get() / "level.scene.json", SceneJson("crate", 4.5f)));
    CHECK(reloader.Poll() == 1);
    CHECK(positionOf("crate") == 4.5f);
    CHECK(scene.GetEntityCount() == 1);

    // An invalid scene leaves the live scene untouched.
    REQUIRE(Rewrite(temporary.Get() / "level.scene.json",
                    R"({"format":"GameEngine.Scene","version":9,"entities":[]})"));
    CHECK(reloader.Poll() == 0);
    CHECK(positionOf("crate") == 4.5f);
    CHECK(scene.GetEntityCount() == 1);
    REQUIRE(results.size() == 2);
    CHECK(results[0]);
    CHECK(!results[1]);

    scene.Update(0.016f);
    CHECK(systemRuns == 1); // re-registered once; the failed reload changed nothing
}
