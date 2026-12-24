// MigrationTests.cpp
// ENG-P2-003: committed fixtures for every supported persistent format version
// (save v1, scene v1/v2/v3, input bindings v1) plus stable scene identity,
// references, parent-by-ID reordering and template remapping contracts.
#include "Engine/Gameplay/SaveGame.hpp"
#include "Engine/Input/ActionMap.hpp"
#include "Engine/Scene/Identity.hpp"
#include "Engine/Scene/SceneSerializer.hpp"

#include <filesystem>
#include <fstream>
#include <iostream>
#include <iterator>
#include <string>

using namespace Engine;

namespace {

int failures = 0;

#define CHECK(condition)                                                                           \
    do {                                                                                           \
        if (!(condition)) {                                                                        \
            ++failures;                                                                            \
            std::cerr << __LINE__ << ": " #condition "\n";                                         \
        }                                                                                          \
    } while (false)

std::filesystem::path Fixture(const char *name) {
    return std::filesystem::path(MIGRATION_FIXTURE_ROOT) / name;
}

std::string ReadFixture(const char *name) {
    std::ifstream in(Fixture(name), std::ios::binary);
    return std::string(std::istreambuf_iterator<char>(in), {});
}

void SaveFixture() {
    const std::string text = ReadFixture("save-v1.json");
    CHECK(!text.empty());
    Gameplay::SaveData data;
    std::string error;
    CHECK(Gameplay::SaveFile::Parse(text, data, error) == Gameplay::SaveStatus::Ok);
    CHECK(error.empty());
    CHECK(data.GetInt("coins") == 12);
    CHECK(data.GetString("level") == "Meadow");
    CHECK(data.GetBool("muted") == false);
    CHECK(Gameplay::SaveFile::Serialize(data) == text);

    Gameplay::SaveData newer;
    CHECK(Gameplay::SaveFile::Parse(
              R"({"format":"GameEngine.Save","version":2,"checksum":"0","fields":[]})", newer,
              error) == Gameplay::SaveStatus::VersionTooNew);
}

void SceneFixture() {
    std::string error;
    {
        Scene::Scene scene;
        const std::string text = ReadFixture("scene-v1.json");
        CHECK(!text.empty());
        CHECK(Scene::SceneSerializer::Load(text, scene, error));
        CHECK(scene.GetEntityCount() == 2);
        std::string saved;
        CHECK(Scene::SceneSerializer::Save(scene, saved, error));
        CHECK(saved == text);
    }
    {
        Scene::Scene scene;
        const std::string text = ReadFixture("scene-v2.json");
        CHECK(!text.empty());
        CHECK(Scene::SceneSerializer::Load(text, scene, error));
        CHECK(scene.GetEntityCount() == 2);
        const auto entities = scene.GetEntities();
        CHECK(scene.Get<Scene::Transform3D>(entities[1]) != nullptr);
        CHECK(scene.Get<Scene::Hierarchy>(entities[1])->parent == entities[0]);
        CHECK(scene.FindByIdentity("root").IsValid() == false); // v2 has no IDs
        std::string saved;
        CHECK(Scene::SceneSerializer::Save(scene, saved, error));
        CHECK(saved == text);
    }
    {
        Scene::Scene scene;
        const std::string text = ReadFixture("scene-v3.json");
        CHECK(!text.empty());
        CHECK(Scene::SceneSerializer::Load(text, scene, error));
        CHECK(scene.GetEntityCount() == 2);
        const auto root = scene.FindByIdentity("root");
        const auto child = scene.FindByIdentity("child");
        CHECK(root.IsValid());
        CHECK(child.IsValid());
        CHECK(scene.Get<Scene::Hierarchy>(child)->parent == root);
        CHECK(scene.Get<Scene::Identity>(root)->id == "root");
        const auto *reference = scene.Get<Scene::EntityRef>(child);
        CHECK(reference != nullptr && reference->id == "root");
        CHECK(scene.Resolve(*reference) == root);
        std::string saved;
        CHECK(Scene::SceneSerializer::Save(scene, saved, error));
        CHECK(saved == text);
    }
}

void IdentityContracts() {
    CHECK(!Scene::IsValidPersistentId(""));
    CHECK(!Scene::IsValidPersistentId("bad id"));
    CHECK(!Scene::IsValidPersistentId("bad/id"));
    CHECK(!Scene::IsValidPersistentId(std::string(129, 'a')));
    CHECK(Scene::IsValidPersistentId("level:1"));
    CHECK(Scene::IsValidPersistentId("level:root-1_a.b"));
    std::string error;

    {
        // Forward parent and reference IDs are resolved in a second pass.
        Scene::Scene scene;
        CHECK(Scene::SceneSerializer::Load(
            R"({"format":"GameEngine.Scene","version":3,"entities":[
                {"id":"child","parent":"root","reference":"root"},
                {"id":"root","parent":null}
            ]})",
            scene, error));
        const auto root = scene.FindByIdentity("root");
        const auto child = scene.FindByIdentity("child");
        CHECK(root.IsValid() && child.IsValid());
        CHECK(scene.Get<Scene::Hierarchy>(child)->parent == root);
        CHECK(scene.Get<Scene::Hierarchy>(root)->parent.IsValid() == false);
        CHECK(scene.Resolve(Scene::EntityRef{"root"}) == root);
    }
    {
        // Reordering the entity array preserves parents and references.
        Scene::Scene scene;
        CHECK(Scene::SceneSerializer::Load(ReadFixture("scene-v3.json"), scene, error));
        std::string saved;
        CHECK(Scene::SceneSerializer::Save(scene, saved, error));
        CHECK(saved.find("\"parent\": \"root\"") != std::string::npos);
        const auto child = scene.FindByIdentity("child");
        const auto root = scene.FindByIdentity("root");
        CHECK(scene.Get<Scene::Hierarchy>(child)->parent == root);
    }
    {
        // Duplicate IDs, dangling references/parents and cycles are rejected
        // without replacing the live scene.
        Scene::Scene scene;
        CHECK(Scene::SceneSerializer::Load(ReadFixture("scene-v3.json"), scene, error));
        const std::string before = [&] {
            std::string text;
            Scene::SceneSerializer::Save(scene, text, error);
            return text;
        }();
        const char *bad[] = {
            R"({"format":"GameEngine.Scene","version":3,"entities":[{"id":"a"},{"id":"a"}]})",
            R"({"format":"GameEngine.Scene","version":3,"entities":[{"id":"a","parent":"missing"}]})",
            R"({"format":"GameEngine.Scene","version":3,"entities":[{"id":"a","reference":"missing"}]})",
            R"({"format":"GameEngine.Scene","version":3,"entities":[{"id":"a","parent":"a"}]})",
            R"({"format":"GameEngine.Scene","version":3,"entities":[{"id":"a","parent":"b"},{"id":"b","parent":"a"}]})",
            R"({"format":"GameEngine.Scene","version":3,"entities":[{"tag":{"name":"no id"}}]})",
            R"({"format":"GameEngine.Scene","version":3,"entities":[{"id":"bad id"}]})",
            R"({"format":"GameEngine.Scene","version":2,"entities":[{"id":"a"}]})",
            R"({"format":"GameEngine.Scene","version":2,"entities":[{"reference":"a"}]})",
            R"({"format":"GameEngine.Scene","version":4,"entities":[]})",
        };
        for (const char *document : bad) {
            CHECK(!Scene::SceneSerializer::Load(document, scene, error));
            CHECK(!error.empty());
            std::string after;
            CHECK(Scene::SceneSerializer::Save(scene, after, error));
            CHECK(after == before);
        }
    }
    {
        // Template remapping updates IDs and references atomically; duplicate
        // destinations or unknown sources fail without partial changes.
        Scene::Scene scene;
        CHECK(Scene::SceneSerializer::Load(ReadFixture("scene-v3.json"), scene, error));
        Scene::IdentityMap duplicate{{"root", "same"}, {"child", "same"}};
        CHECK(!scene.RemapIdentities(duplicate, error));
        CHECK(error.find("collision") != std::string::npos);
        CHECK(scene.FindByIdentity("root").IsValid());
        CHECK(scene.FindByIdentity("child").IsValid());
        CHECK(!scene.RemapIdentities({{"missing", "other"}}, error));
        CHECK(error.find("unknown") != std::string::npos);

        Scene::IdentityMap swap{{"root", "child"}, {"child", "root"}};
        CHECK(scene.RemapIdentities(swap, error));
        const auto oldChild = scene.FindByIdentity("root");
        const auto oldRoot = scene.FindByIdentity("child");
        CHECK(oldChild.IsValid() && oldRoot.IsValid());
        CHECK(scene.Get<Scene::Hierarchy>(oldChild)->parent == oldRoot);
        CHECK(scene.Resolve(Scene::EntityRef{"child"}) == oldRoot);
        std::string saved;
        CHECK(Scene::SceneSerializer::Save(scene, saved, error));
        Scene::Scene reloaded;
        CHECK(Scene::SceneSerializer::Load(saved, reloaded, error));
        CHECK(reloaded.FindByIdentity("root").IsValid());
        CHECK(reloaded.FindByIdentity("child").IsValid());
        const auto reloadedChild = reloaded.FindByIdentity("root");
        const auto reloadedRoot = reloaded.FindByIdentity("child");
        CHECK(reloaded.Get<Scene::Hierarchy>(reloadedChild)->parent == reloadedRoot);
        CHECK(reloaded.Get<Scene::EntityRef>(reloadedChild)->id == "child");
    }
}

void BindingFixture() {
    const std::string text = ReadFixture("bindings-v1.json");
    CHECK(!text.empty());
    ActionMap map;
    map.AddAction("jump", ActionType::Button, 0.2f);
    std::string error;
    CHECK(map.LoadBindings(text, error));
    CHECK(error.empty());
    const ActionId jump = map.Find("jump");
    CHECK(jump != kInvalidAction);
    CHECK(map.GetBindings(jump).size() == 1);
    CHECK(map.GetBindings(jump)[0].device == BindingDevice::Key);
    CHECK(map.GetBindings(jump)[0].code == static_cast<int>(Key::Space));
    CHECK(map.SaveBindings() == text);
}

} // namespace

int main() {
    try {
        SaveFixture();
        SceneFixture();
        IdentityContracts();
        BindingFixture();
    } catch (const std::exception &exception) {
        ++failures;
        std::cerr << "unhandled exception: " << exception.what() << "\n";
    }
    std::cout << "migration contracts failures=" << failures << "\n";
    return failures ? 1 : 0;
}
