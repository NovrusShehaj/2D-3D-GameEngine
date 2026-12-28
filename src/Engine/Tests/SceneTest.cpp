// SceneTest.cpp
// P09: entity lifetime, components, ordered systems, events, serialization,
// version rejection, fixture round-trip, and scene transition.
#include "Engine/Scene/Scene.hpp"
#include "AllocationProbe.hpp"
#include "Engine/Assets/AssetManager.hpp"
#include "Engine/Scene/SceneManager.hpp"
#include "Engine/Scene/SceneSerializer.hpp"
#include "TestFramework.hpp"

#include <chrono>
#include <cstdlib>
#include <filesystem>
#include <fstream>
#include <iostream>
#include <new>
#include <stdexcept>
#include <string>
#include <vector>

namespace {
using Engine::Scene::Camera;
using Engine::Scene::Entity;
using Engine::Scene::EntityRef;
using Engine::Scene::Identity;
using Engine::Scene::IdentityMap;
using Engine::Scene::Scene;
using Engine::Scene::SceneSerializer;
using Engine::Scene::Sprite;
using Engine::Scene::Tag;
using Engine::Scene::TilemapRef;
using Engine::Scene::Transform2D;

std::filesystem::path AssetRoot() { return std::filesystem::current_path() / "tests" / "assets"; }

bool WriteFile(const std::filesystem::path &path, const std::string &contents) {
    std::ofstream output(path, std::ios::binary);
    if (!output) {
        return false;
    }
    output.write(contents.data(), static_cast<std::streamsize>(contents.size()));
    return static_cast<bool>(output);
}

bool ReadFile(const std::filesystem::path &path, std::string &contents) {
    std::ifstream input(path, std::ios::binary);
    if (!input) {
        return false;
    }
    input.seekg(0, std::ios::end);
    const std::streamoff size = input.tellg();
    if (size < 0) {
        return false;
    }
    input.seekg(0, std::ios::beg);
    contents.resize(static_cast<std::size_t>(size));
    if (size > 0) {
        input.read(contents.data(), size);
    }
    return static_cast<bool>(input);
}

void MakeScene(Scene &scene) {
    Entity hero = scene.CreateEntity();
    scene.Add(hero, Tag{"hero"});
    Transform2D transform;
    transform.position = {10.0f, 20.0f};
    transform.scale = {2.0f, 3.0f};
    transform.rotation = 0.5f;
    scene.Add(hero, transform);
    Sprite sprite;
    sprite.texture = "sprites/hero.png";
    sprite.source = {1.0f, 2.0f, 3.0f, 4.0f};
    sprite.tint = {0.1f, 0.2f, 0.3f, 0.4f};
    sprite.layer = 2;
    sprite.order = 3;
    sprite.flipX = true;
    scene.Add(hero, sprite);
    scene.Add(hero, TilemapRef{"maps/level.json"});
    Camera camera;
    camera.position = {5.0f, 6.0f};
    camera.zoom = 2.0f;
    camera.primary = false;
    scene.Add(hero, camera);

    Entity enemy = scene.CreateEntity();
    scene.Add(enemy, Tag{"enemy"});
    scene.Add(enemy, Transform2D{{30.0f, 40.0f}, {1.0f, 1.0f}, 0.0f});
}

void TestEntityLifetimeAndComponents() {
    Scene scene;
    Entity first = scene.CreateEntity();
    Entity second = scene.CreateEntity();
    REQUIRE(first.IsValid() && second.IsValid());
    CHECK(scene.GetEntityCount() == 2);
    scene.Add(first, Tag{"first"});
    Transform2D transform;
    transform.position = {1.0f, 2.0f};
    scene.Add(first, transform);
    REQUIRE(scene.Get<Tag>(first) != nullptr);
    CHECK(scene.Get<Tag>(first)->name == "first");
    REQUIRE(scene.Get<Transform2D>(first) != nullptr);
    CHECK(scene.Get<Transform2D>(first)->position.x == 1.0f);

    CHECK(scene.DestroyEntity(first));
    CHECK(!scene.IsAlive(first));
    CHECK(scene.Get<Tag>(first) == nullptr);
    CHECK(scene.GetEntityCount() == 1);
    CHECK(!scene.DestroyEntity(first));

    Entity third = scene.CreateEntity();
    CHECK(third.GetIndex() == first.GetIndex());
    CHECK(third != first);
    CHECK(scene.IsAlive(third));
    REQUIRE_THROWS_AS(scene.Add(first, Tag{"stale"}), std::invalid_argument);
    CHECK(scene.DestroyEntity(third));
    CHECK(scene.DestroyEntity(second));
    CHECK(scene.GetEntityCount() == 0);
}

void TestIterationSystemsAndEvents() {
    Scene scene;
    for (int i = 0; i < 100; ++i) {
        Entity entity = scene.CreateEntity();
        scene.Add(entity, Transform2D{{static_cast<float>(i), 0.0f}, {1.0f, 1.0f}, 0.0f});
    }
    const auto entities = scene.GetEntities();
    REQUIRE(entities.size() == 100);
    for (Entity entity : entities) {
        CHECK(scene.DestroyEntity(entity));
    }
    CHECK(scene.GetEntityCount() == 0);
    CHECK(scene.View<Transform2D>().empty());

    std::vector<int> order;
    scene.AddSystem(Scene::SystemPhase::FixedUpdate, [&](Scene &, float) { order.push_back(1); });
    scene.AddSystem(Scene::SystemPhase::FixedUpdate, [&](Scene &, float) { order.push_back(2); });
    scene.AddSystem(Scene::SystemPhase::Update, [&](Scene &, float) { order.push_back(3); });
    scene.FixedUpdate(0.1f);
    CHECK(order == std::vector<int>({1, 2}));
    scene.Update(0.1f);
    CHECK(order == std::vector<int>({1, 2, 3}));

    struct Ping {
        int value = 0;
    };
    int sum = 0;
    auto subscription =
        scene.GetEvents().Subscribe<Ping>([&](const Ping &event) { sum += event.value; });
    CHECK(scene.GetEvents().Publish(Ping{5}));
    CHECK(scene.GetEvents().Publish(Ping{7}));
    CHECK(sum == 12);
    CHECK(scene.GetEvents().Unsubscribe(subscription));
    CHECK(!scene.GetEvents().Publish(Ping{9}));
    CHECK(sum == 12);
}

void TestSerializerRoundTrip() {
    Scene scene;
    MakeScene(scene);
    std::string error;
    std::string saved;
    REQUIRE(SceneSerializer::Save(scene, saved, error));
    CHECK(!saved.empty());
    if (const char *fixture = std::getenv("ENGINE_SCENE_FIXTURE_OUT")) {
        CHECK(WriteFile(fixture, saved));
        return;
    }

    Scene loaded;
    REQUIRE(SceneSerializer::Load(saved, loaded, error));
    CHECK(loaded.GetEntityCount() == 2);
    const auto entities = loaded.GetEntities();
    REQUIRE(entities.size() == 2);
    const Tag *tag = loaded.Get<Tag>(entities[0]);
    REQUIRE(tag != nullptr);
    CHECK(tag->name == "hero");
    const Sprite *sprite = loaded.Get<Sprite>(entities[0]);
    REQUIRE(sprite != nullptr);
    CHECK(sprite->texture == "sprites/hero.png");
    CHECK(sprite->source.width == 3.0f);
    CHECK(sprite->tint.a == 0.4f);
    CHECK(sprite->flipX);
    CHECK(loaded.Get<Camera>(entities[0]) != nullptr);
    CHECK(loaded.Get<TilemapRef>(entities[0]) != nullptr);

    std::string second;
    REQUIRE(SceneSerializer::Save(loaded, second, error));
    CHECK(saved == second);

    std::string fixtureContents;
    REQUIRE(ReadFile(AssetRoot() / "scene-v1.json", fixtureContents));
    Scene fixtureScene;
    REQUIRE(SceneSerializer::Load(fixtureContents, fixtureScene, error));
    std::string normalised;
    REQUIRE(SceneSerializer::Save(fixtureScene, normalised, error));
    CHECK(normalised == fixtureContents);
}

void TestVersionRejection() {
    Scene scene;
    std::string error;
    CHECK(!SceneSerializer::Load(R"({"format":"GameEngine.Scene","version":4,"entities":[]})",
                                 scene, error));
    CHECK(error.find("version") != std::string::npos);
    CHECK(SceneSerializer::Load(R"({"format":"GameEngine.Scene","version":1,"entities":[]})", scene,
                                error));
    CHECK(scene.GetEntityCount() == 0);
}

// A malformed entities array must not be reported as a successful load, and a
// rejected document must leave the caller's scene untouched. A non-array or
// absent entities is a corrupt document; a legitimately empty array is valid.
void TestSerializerRejectsMalformedEntities() {
    Scene scene;
    const Entity existing = scene.CreateEntity();
    scene.Add(existing, Tag{"keep"});
    std::string error;
    const auto scenePreserved = [&scene, existing] {
        const auto entities = scene.GetEntities();
        const Tag *tag = scene.Get<Tag>(existing);
        return entities.size() == 1 && entities[0] == existing && tag != nullptr &&
               tag->name == "keep";
    };

    // entities is an object, not an array: a shape mismatch. An empty object has
    // no scalar descendants, so this also checks kind-based presence (Has).
    CHECK(!SceneSerializer::Load(R"({"format":"GameEngine.Scene","version":1,"entities": {}})",
                                 scene, error));
    CHECK(error == "entities is not an array");
    CHECK(scenePreserved());
    CHECK(!SceneSerializer::Load(
        R"({"format":"GameEngine.Scene","version":1,"entities": {"0": {}}})", scene, error));
    CHECK(error == "entities is not an array");
    CHECK(scenePreserved());

    // entities missing entirely is not a loadable scene either.
    CHECK(!SceneSerializer::Load(R"({"format":"GameEngine.Scene","version":1})", scene, error));
    CHECK(error == "scene has no entities array");
    CHECK(scenePreserved());

    // entities is a scalar, not an array.
    CHECK(!SceneSerializer::Load(R"({"format":"GameEngine.Scene","version":1,"entities": 3})",
                                 scene, error));
    CHECK(error == "entities is not an array");
    CHECK(scenePreserved());

    // Other rejected documents (parse, format and version errors) also leave the
    // existing scene alone.
    CHECK(!SceneSerializer::Load("{not json", scene, error));
    CHECK(scenePreserved());
    CHECK(!SceneSerializer::Load(R"({"format":"Other","version":1,"entities":[]})", scene, error));
    CHECK(scenePreserved());
    CHECK(!SceneSerializer::Load(R"({"format":"GameEngine.Scene","version":4,"entities":[]})",
                                 scene, error));
    CHECK(scenePreserved());

    // A genuinely empty scene is still legal, so the guard is not simply
    // "zero entities is an error". A successful load replaces the old contents.
    CHECK(SceneSerializer::Load(R"({"format":"GameEngine.Scene","version":1,"entities": []})",
                                scene, error));
    CHECK(error.empty());
    CHECK(scene.GetEntityCount() == 0);
}

void TestSceneManagerTransition() {
    Engine::Assets::AssetManager assets(nullptr, AssetRoot());
    Engine::Scene::SceneManager manager;
    std::string error;
    REQUIRE(manager.Load(assets, "scene-v1.json", error));
    REQUIRE(manager.GetActive() != nullptr);
    CHECK(manager.GetEntityCount() == 2);
    CHECK(assets.GetLiveAssetCount() == 0);
    REQUIRE(manager.Transition(assets, "scene-v1.json", error));
    CHECK(manager.GetEntityCount() == 2);
    CHECK(assets.GetLiveAssetCount() == 0);
    manager.Unload();
    CHECK(manager.GetActive() == nullptr);
    CHECK(manager.GetEntityCount() == 0);
    CHECK(assets.GetLiveAssetCount() == 0);
}
void TestIdentityLookupTracksMutation() {
    Scene scene;
    const Entity a = scene.CreateEntity();
    const Entity b = scene.CreateEntity();
    scene.Add(a, Identity{"alpha"});
    scene.Add(b, Identity{"beta"});

    // Add path: both identities resolve, unknown id does not.
    CHECK(scene.FindByIdentity("alpha") == a);
    CHECK(scene.FindByIdentity("beta") == b);
    CHECK(!scene.FindByIdentity("gamma").IsValid());
    CHECK(!scene.FindByIdentity("bad id").IsValid());

    // The borrow predates the lookup and can be reused after it.
    auto &borrow = scene.Add(a, Identity{"borrowed"});
    CHECK(scene.FindByIdentity("borrowed") == a);
    borrow.id = "edited";
    CHECK(!scene.FindByIdentity("borrowed").IsValid());
    CHECK(scene.Resolve(EntityRef{"edited"}) == a);

    auto *identity = scene.Get<Identity>(a);
    REQUIRE(identity != nullptr);
    CHECK(scene.FindByIdentity("edited") == a);
    identity->id = "edited-again";
    CHECK(!scene.FindByIdentity("edited").IsValid());
    CHECK(scene.FindByIdentity("edited-again") == a);

    // Replace an existing identity's id on the same entity.
    scene.Add(a, Identity{"alpha2"});
    CHECK(scene.FindByIdentity("alpha2") == a);
    CHECK(!scene.FindByIdentity("alpha").IsValid());

    // Direct identity removal drops the ID.
    CHECK(scene.Remove<Identity>(b));
    CHECK(!scene.FindByIdentity("beta").IsValid());
    CHECK(scene.FindByIdentity("alpha2") == a);

    // DestroyEntity removes the identity. Remove<Identity> only strips
    // the component, so b is still alive; a and b are both destroyed here.
    CHECK(scene.DestroyEntity(a));
    CHECK(scene.DestroyEntity(b));
    CHECK(!scene.FindByIdentity("alpha2").IsValid());
    CHECK(scene.GetEntityCount() == 0);

    // RemapIdentities publishes the new IDs.
    {
        Scene mapped;
        const Entity x = mapped.CreateEntity();
        const Entity y = mapped.CreateEntity();
        mapped.Add(x, Identity{"one"});
        mapped.Add(y, Identity{"two"});
        CHECK(mapped.FindByIdentity("one") == x);
        std::string error;
        CHECK(mapped.RemapIdentities(IdentityMap{{"one", "ten"}, {"two", "twenty"}}, error));
        CHECK(error.empty());
        CHECK(mapped.FindByIdentity("ten") == x);
        CHECK(mapped.FindByIdentity("twenty") == y);
        CHECK(!mapped.FindByIdentity("one").IsValid());
        CHECK(!mapped.FindByIdentity("two").IsValid());

        // A rejected remap leaves the scene untouched.
        std::string bad;
        CHECK(!mapped.RemapIdentities(IdentityMap{{"one", "nope"}}, bad));
        CHECK(!bad.empty());
        CHECK(mapped.FindByIdentity("ten") == x);
        CHECK(mapped.FindByIdentity("twenty") == y);
    }

    // Clear drops every identity.
    {
        Scene cleared;
        const Entity c = cleared.CreateEntity();
        cleared.Add(c, Identity{"keep"});
        CHECK(cleared.FindByIdentity("keep") == c);
        cleared.Clear();
        CHECK(!cleared.FindByIdentity("keep").IsValid());
    }

    // Resolve() follows the same IDs.
    {
        Scene resolved;
        const Entity root = resolved.CreateEntity();
        resolved.Add(root, Identity{"root"});
        CHECK(resolved.Resolve(EntityRef{"root"}) == root);
        CHECK(!resolved.Resolve(EntityRef{"missing"}).IsValid());
    }
}

} // namespace

ENGINE_TEST(scene, entity_lifetime_and_components) { TestEntityLifetimeAndComponents(); }
ENGINE_TEST(scene, iteration_systems_and_events) { TestIterationSystemsAndEvents(); }
ENGINE_TEST(scene, serializer_round_trip_and_fixture) { TestSerializerRoundTrip(); }
ENGINE_TEST(scene, serializer_version_rejection) { TestVersionRejection(); }
ENGINE_TEST(scene, serializer_rejects_malformed_entity_arrays) {
    TestSerializerRejectsMalformedEntities();
}
ENGINE_TEST(scene, identity_lookup_tracks_mutation) { TestIdentityLookupTracksMutation(); }
ENGINE_TEST(scene, manager_transition_has_no_leaks) { TestSceneManagerTransition(); }

// ---------------------------------------------------------------------------
// ENG-P0-004 (F03): transactional scene decode
// ---------------------------------------------------------------------------

namespace {

std::string SaveOrEmpty(const Scene &scene) {
    std::string json;
    std::string error;
    return SceneSerializer::Save(scene, json, error) ? json : std::string();
}

// Pattern: 'e' = empty entity, 't' = entity with a tag (its index as name).
void Build(Scene &scene, const std::string &pattern) {
    for (std::size_t i = 0; i < pattern.size(); ++i) {
        const Entity entity = scene.CreateEntity();
        if (pattern[i] == 't') {
            scene.Add(entity, Tag{std::to_string(i)});
        }
    }
}

} // namespace

ENGINE_TEST(scene, serializer_round_trips_empty_entities_exactly) {
    for (const std::string pattern : {"", "e", "te", "et", "eete", "tetetee", "etttte"}) {
        Scene original;
        Build(original, pattern);
        const std::string saved = SaveOrEmpty(original);
        REQUIRE(!saved.empty());
        Scene loaded;
        std::string error;
        REQUIRE(SceneSerializer::Load(saved, loaded, error));
        CHECK(loaded.GetEntityCount() == pattern.size());
        const auto entities = loaded.GetEntities();
        REQUIRE(entities.size() == pattern.size());
        for (std::size_t i = 0; i < pattern.size(); ++i) {
            const Tag *tag = loaded.Get<Tag>(entities[i]);
            CHECK((tag != nullptr) == (pattern[i] == 't'));
            CHECK(tag == nullptr || tag->name == std::to_string(i));
        }
        CHECK(SaveOrEmpty(loaded) == saved);
    }

    Scene many;
    for (int i = 0; i < 1000; ++i) {
        many.CreateEntity();
    }
    const std::string saved = SaveOrEmpty(many);
    Scene loaded;
    std::string error;
    REQUIRE(SceneSerializer::Load(saved, loaded, error));
    CHECK(loaded.GetEntityCount() == 1000);
    CHECK(SaveOrEmpty(loaded) == saved);
}

ENGINE_TEST(scene, serializer_failed_load_preserves_scene_systems_and_handlers) {
    Scene scene;
    MakeScene(scene);
    int systemRuns = 0;
    int events = 0;
    scene.AddSystem(Scene::SystemPhase::Update, [&](Scene &, float) { ++systemRuns; });
    scene.GetEvents().Subscribe<int>([&](const int &) { ++events; });
    const std::string before = SaveOrEmpty(scene);
    REQUIRE(!before.empty());

    const std::string head = R"({"format":"GameEngine.Scene","version":1,)";
    const struct {
        std::string json;
        const char *expect;
    } cases[] = {
        {head + R"("entities":false})", "entities"},
        {head + R"("entities":{}})", "entities"},
        {head + R"("entities":"none"})", "entities"},
        {R"({"format":"GameEngine.Scene","version":1})", "entities"},
        {head + R"("entities":[{}, 1]})", "entities.1"},
        {head + R"("entities":[{"widget":{}}]})", "widget"},
        {head + R"("entities":[{"tag":{"name":7}}]})", "entities.0.tag.name"},
        {head + R"("entities":[{"tag":"hero"}]})", "entities.0.tag"},
        {head + R"("entities":[{"transform":{"x":"1"}}]})", "entities.0.transform.x"},
        {head + R"("entities":[{"transform":{"x":1e39}}]})", "entities.0.transform.x"},
        {head + R"("entities":[{"sprite":{"layer":1.5}}]})", "entities.0.sprite.layer"},
        {head + R"("entities":[{"sprite":{"order":1e10}}]})", "entities.0.sprite.order"},
        {head + R"("entities":[{"camera":{"primary":1}}]})", "entities.0.camera.primary"},
        {head + R"("entities":[{"camera":{"zoom":null}}]})", "entities.0.camera.zoom"},
        {head + R"("entities":[], "extra":1})", "extra"},
        {head + R"("entities":[]} trailing)", "trailing"},
        {head + R"("entities":[], "entities":[]})", "duplicate"},
        {R"({"format":"GameEngine.Scene","version":4,"entities":[]})", "newer"},
        {R"({"format":"GameEngine.Scene","version":1.5,"entities":[]})", "version"},
        {R"({"format":"GameEngine.Scene","version":"1","entities":[]})", "version"},
        {R"({"format":"GameEngine.Other","version":1,"entities":[]})", "format"},
        {R"([1,2,3])", "object"},
    };
    for (const auto &item : cases) {
        std::string error;
        CHECK(!SceneSerializer::Load(item.json, scene, error));
        CHECK(error.find(item.expect) != std::string::npos);
        if (error.find(item.expect) == std::string::npos) {
            std::cerr << "  unexpected error for " << item.json << ": " << error << '\n';
        }
        CHECK(SaveOrEmpty(scene) == before);
    }
    scene.Update(0.1f);
    CHECK(systemRuns == 1);
    CHECK(scene.GetEvents().Publish(1) && events == 1);

    // A successful load replaces entities and components but keeps systems and handlers.
    std::string error;
    REQUIRE(SceneSerializer::Load(head + R"("entities":[{}]})", scene, error));
    CHECK(scene.GetEntityCount() == 1);
    scene.Update(0.1f);
    CHECK(systemRuns == 2);
    CHECK(scene.GetEvents().Publish(1) && events == 2);
}

ENGINE_TEST(scene, manager_failed_transition_keeps_the_active_scene) {
    const auto directory =
        std::filesystem::temp_directory_path() /
        ("engine-scene-transition-" +
         std::to_string(std::chrono::steady_clock::now().time_since_epoch().count()));
    std::filesystem::create_directories(directory);
    REQUIRE(WriteFile(directory / "good.json",
                      R"({"format":"GameEngine.Scene","version":1,"entities":[{},{}]})"));
    REQUIRE(WriteFile(directory / "bad.json",
                      R"({"format":"GameEngine.Scene","version":1,"entities":false})"));
    {
        Engine::Assets::AssetManager assets(nullptr, directory);
        Engine::Scene::SceneManager manager;
        std::string error;
        REQUIRE(manager.Load(assets, "good.json", error));
        Scene *active = manager.GetActive();
        REQUIRE(active != nullptr);
        int runs = 0;
        active->AddSystem(Scene::SystemPhase::FixedUpdate, [&](Scene &, float) { ++runs; });
        CHECK(!manager.Transition(assets, "bad.json", error));
        CHECK(!error.empty());
        CHECK(!manager.Transition(assets, "missing.json", error));
        CHECK(manager.GetActive() == active);
        CHECK(manager.GetEntityCount() == 2);
        active->FixedUpdate(0.1f);
        CHECK(runs == 1);
        CHECK(assets.GetLiveAssetCount() == 0);
    }
    std::filesystem::remove_all(directory);
}

// ---------------------------------------------------------------------------
// ENG-P1-001 (F02): lifetime domains
// ---------------------------------------------------------------------------

namespace Engine::Scene {
// Test-only seam declared as a friend in Scene.hpp: jump a slot's generation
// to the edge of the 32-bit range instead of looping four billion times.
struct SceneTestAccess {
    static void SetGeneration(Scene &scene, Entity entity, std::uint32_t generation) {
        scene.m_Entities[entity.index - 1u].generation = generation;
    }
};
} // namespace Engine::Scene

ENGINE_TEST(scene, cleared_scene_rejects_old_handles) {
    Scene scene;
    const Entity old = scene.CreateEntity();
    scene.Add(old, Tag{"old"});
    const std::uint32_t world = scene.GetWorldId();
    scene.Clear();
    CHECK(scene.GetWorldId() != world);
    const Entity next = scene.CreateEntity();
    scene.Add(next, Tag{"next"});
    CHECK(next.GetIndex() == old.GetIndex() && next.GetGeneration() == old.GetGeneration());
    CHECK(old != next);
    CHECK(!scene.IsAlive(old));
    CHECK(scene.IsAlive(next));
    CHECK(scene.Get<Tag>(old) == nullptr);
    CHECK(!scene.Has<Tag>(old));
    CHECK(!scene.Remove<Tag>(old));
    CHECK(!scene.DestroyEntity(old));
    REQUIRE_THROWS_AS(scene.Add(old, Tag{"stale"}), std::invalid_argument);
    REQUIRE(scene.Get<Tag>(next) != nullptr);
    CHECK(scene.Get<Tag>(next)->name == "next");

    // A successful load into the scene also starts a new domain.
    std::string json;
    std::string error;
    REQUIRE(SceneSerializer::Save(scene, json, error));
    REQUIRE(SceneSerializer::Load(json, scene, error));
    CHECK(!scene.IsAlive(next));
    CHECK(scene.GetEntityCount() == 1);
    CHECK(scene.IsAlive(scene.GetEntities().front()));
}

ENGINE_TEST(scene, foreign_scene_handles_are_rejected) {
    Scene first;
    Scene second;
    const Entity a = first.CreateEntity();
    const Entity b = second.CreateEntity();
    first.Add(a, Tag{"first"});
    second.Add(b, Tag{"second"});
    CHECK(a.GetIndex() == b.GetIndex() && a.GetGeneration() == b.GetGeneration());
    CHECK(a != b);
    CHECK(!second.IsAlive(a) && !first.IsAlive(b));
    CHECK(second.Get<Tag>(a) == nullptr && first.Get<Tag>(b) == nullptr);
    CHECK(!second.DestroyEntity(a));
    CHECK(second.IsAlive(b));
    CHECK(Entity{} != a && !first.IsAlive(Entity{}));
}

ENGINE_TEST(scene, wrapped_generations_retire_their_slot) {
    Scene scene;
    Entity entity = scene.CreateEntity();
    Engine::Scene::SceneTestAccess::SetGeneration(scene, entity, Scene::kMaxGeneration - 1u);
    entity = scene.GetEntities().front();
    CHECK(entity.GetGeneration() == Scene::kMaxGeneration - 1u);
    CHECK(scene.DestroyEntity(entity));
    const Entity last = scene.CreateEntity(); // reuses the slot at the final generation
    CHECK(last.GetIndex() == entity.GetIndex() && last.GetGeneration() == Scene::kMaxGeneration);
    CHECK(scene.DestroyEntity(last));
    const Entity fresh = scene.CreateEntity(); // the exhausted slot is never reissued
    CHECK(fresh.GetIndex() != entity.GetIndex());
    CHECK(!scene.IsAlive(entity) && !scene.IsAlive(last) && scene.IsAlive(fresh));
    for (std::uint32_t generation : {0u, 1u, 2u, Scene::kMaxGeneration}) {
        CHECK(!scene.IsAlive(Entity{entity.GetIndex(), generation, scene.GetWorldId()}));
    }
}

#if !defined(ENGINE_STL_ALLOCATES_IN_NOEXCEPT)
ENGINE_TEST(scene, failed_allocation_leaves_scene_and_handles_intact) {
    Scene scene;
    const Entity keeper = scene.CreateEntity();
    scene.Add(keeper, Tag{"keeper"});
    std::size_t failures = 0;
    for (int point = 0; point < 40; ++point) {
        const std::size_t before = scene.GetEntityCount();
        Entity created;
        Probe::failAfter = point;
        try {
            created = scene.CreateEntity();
            scene.Add(created, Tag{"a component name long enough to need the heap"});
            scene.Add(created, Transform2D{{1.0f, 2.0f}, {1.0f, 1.0f}, 0.0f});
        } catch (const std::bad_alloc &) {
            ++failures;
        }
        Probe::failAfter = -1;
        // Either the entity exists or the count is unchanged; pools never hold
        // a component for a dead or missing entity.
        CHECK(scene.GetEntityCount() == before || scene.IsAlive(created));
        for (const Entity entity : scene.View<Tag>()) {
            CHECK(scene.IsAlive(entity) && scene.Get<Tag>(entity) != nullptr);
        }
        for (const Entity entity : scene.View<Transform2D>()) {
            CHECK(scene.IsAlive(entity) && scene.Get<Transform2D>(entity) != nullptr);
        }
        REQUIRE(scene.Get<Tag>(keeper) != nullptr);
        CHECK(scene.Get<Tag>(keeper)->name == "keeper");
    }
    CHECK(failures > 0);
    // DestroyEntity reserves nothing at runtime: it succeeds with every
    // allocation failing and does not even attempt one.
    for (const Entity entity : scene.GetEntities()) {
        Probe::failAfter = 0;
        CHECK(scene.DestroyEntity(entity));
        CHECK(Probe::failAfter == 0);
        Probe::failAfter = -1;
    }
    CHECK(scene.GetEntityCount() == 0);
}
#endif

// ---------------------------------------------------------------------------
// ENG-P1-002 (F04): safe system and event dispatch
// ---------------------------------------------------------------------------

ENGINE_TEST(scene, systems_added_or_cleared_during_dispatch_apply_next_tick) {
    Scene scene;
    std::vector<int> order;
    int added = 0;
    scene.AddSystem(Scene::SystemPhase::FixedUpdate, [&](Scene &self, float) {
        order.push_back(1);
        if (added++ == 0) {
            // Enough additions to force the system vector to reallocate.
            for (int i = 0; i < 64; ++i) {
                self.AddSystem(Scene::SystemPhase::FixedUpdate,
                               [&order, i](Scene &, float) { order.push_back(100 + i); });
            }
            self.AddSystem(Scene::SystemPhase::Update, [&](Scene &, float) { order.push_back(9); });
        }
    });
    scene.AddSystem(Scene::SystemPhase::FixedUpdate, [&](Scene &, float) { order.push_back(2); });
    scene.FixedUpdate(0.1f);
    CHECK(order == std::vector<int>({1, 2})); // additions do not run this tick
    CHECK(scene.GetSystemCount(Scene::SystemPhase::FixedUpdate) == 66);
    CHECK(scene.GetSystemCount(Scene::SystemPhase::Update) == 1);
    order.clear();
    scene.FixedUpdate(0.1f);
    REQUIRE(order.size() == 66);
    CHECK(order[0] == 1 && order[1] == 2 && order[2] == 100 && order[65] == 163);
    order.clear();
    scene.Update(0.1f);
    CHECK(order == std::vector<int>({9}));

    // Clearing from inside a system: the rest of this dispatch still runs on
    // the unchanged list; nothing runs on the next one.
    Scene clearing;
    int runs = 0;
    clearing.AddSystem(Scene::SystemPhase::Update, [&](Scene &self, float) {
        ++runs;
        self.Clear();
    });
    clearing.AddSystem(Scene::SystemPhase::Update, [&](Scene &, float) { ++runs; });
    clearing.Update(0.1f);
    CHECK(runs == 2);
    CHECK(clearing.GetSystemCount(Scene::SystemPhase::Update) == 0);
    clearing.Update(0.1f);
    CHECK(runs == 2);

    // Clear then add in one dispatch: only the later addition survives.
    Scene replace;
    replace.AddSystem(Scene::SystemPhase::Update, [&](Scene &self, float) {
        self.ClearSystems();
        self.AddSystem(Scene::SystemPhase::Update, [&](Scene &, float) { runs += 10; });
    });
    replace.Update(0.1f);
    CHECK(replace.GetSystemCount(Scene::SystemPhase::Update) == 1);
    replace.Update(0.1f);
    CHECK(runs == 12);
    REQUIRE_THROWS_AS(replace.AddSystem(Scene::SystemPhase::Update, Scene::System{}),
                      std::invalid_argument);
}

ENGINE_TEST(scene, throwing_and_reentrant_systems_leave_the_scene_usable) {
    Scene scene;
    int later = 0;
    bool thrown = false;
    scene.AddSystem(Scene::SystemPhase::FixedUpdate, [&](Scene &self, float) {
        self.AddSystem(Scene::SystemPhase::FixedUpdate, [&](Scene &, float) { ++later; });
        if (!thrown) {
            thrown = true;
            throw std::runtime_error("system failure");
        }
    });
    REQUIRE_THROWS_AS(scene.FixedUpdate(0.1f), std::runtime_error);
    CHECK(scene.GetSystemCount(Scene::SystemPhase::FixedUpdate) == 2);
    scene.FixedUpdate(0.1f); // not stuck in "dispatching"
    CHECK(later == 1);

    Scene reentrant;
    bool rejected = false;
    reentrant.AddSystem(Scene::SystemPhase::Update, [&](Scene &self, float) {
        try {
            self.Update(0.1f);
        } catch (const std::logic_error &) {
            rejected = true;
        }
    });
    reentrant.Update(0.1f);
    CHECK(rejected);
}

ENGINE_TEST(scene, event_handlers_keep_identity_and_survive_mutation) {
    Engine::Scene::EventBus bus;
    // The audit's probe: a mutable handler's state persists between publishes.
    int calls = 0;
    bus.Subscribe<int>([i = 0, &calls](const int &) mutable { calls = ++i; });
    CHECK(bus.Publish(1) && bus.Publish(1));
    CHECK(calls == 2);

    // Self-removal and removal of a handler that has not run yet.
    int selfRuns = 0;
    int victimRuns = 0;
    Engine::Scene::EventBus::Subscription self = 0;
    Engine::Scene::EventBus::Subscription victim = 0;
    self = bus.Subscribe<float>([&](const float &) {
        ++selfRuns;
        CHECK(bus.Unsubscribe(self));
        CHECK(bus.Unsubscribe(victim));
    });
    victim = bus.Subscribe<float>([&](const float &) { ++victimRuns; });
    CHECK(bus.Publish(1.0f));
    CHECK(selfRuns == 1 && victimRuns == 0);
    CHECK(!bus.Publish(2.0f));
    CHECK(selfRuns == 1);

    // Nested publish, and a subscription added mid-publish runs next time.
    struct Outer {};
    struct Inner {};
    int innerRuns = 0;
    int lateRuns = 0;
    bus.Subscribe<Outer>([&](const Outer &) {
        CHECK(bus.Publish(Inner{}));
        bus.Subscribe<Inner>([&](const Inner &) { ++lateRuns; });
    });
    bus.Subscribe<Inner>([&](const Inner &) { ++innerRuns; });
    CHECK(bus.Publish(Outer{}));
    CHECK(innerRuns == 1 && lateRuns == 0);
    CHECK(bus.Publish(Inner{}));
    CHECK(innerRuns == 2 && lateRuns == 1);

    // Unbounded self-publishing stops at the depth limit instead of overflowing.
    struct Echo {};
    std::size_t echoes = 0;
    bus.Subscribe<Echo>([&](const Echo &) {
        ++echoes;
        bus.Publish(Echo{});
    });
    bus.Publish(Echo{});
    CHECK(echoes == Engine::Scene::EventBus::kMaxPublishDepth);

    // Clear from inside a handler: later handlers are skipped, storage compacts.
    Engine::Scene::EventBus clearing;
    int afterClear = 0;
    clearing.Subscribe<int>([&](const int &) { clearing.Clear(); });
    clearing.Subscribe<int>([&](const int &) { ++afterClear; });
    CHECK(clearing.Publish(1));
    CHECK(afterClear == 0 && clearing.GetSubscriptionCount() == 0);
    CHECK(!clearing.Publish(1));
    REQUIRE_THROWS_AS(clearing.Subscribe<int>(std::function<void(const int &)>{}),
                      std::invalid_argument);
}

ENGINE_TEST(scene, identity_lookup_and_parent_destruction_do_not_allocate) {
    Scene scene;
    const Entity parent = scene.CreateEntity();
    const Entity child = scene.CreateEntity();
    const Entity grandchild = scene.CreateEntity();
    const std::string id = "persistent-id-longer-than-the-small-string-buffer";
    scene.Add(parent, Identity{id});
    REQUIRE(scene.SetParent(child, parent));
    REQUIRE(scene.SetParent(grandchild, child));

    Probe::failAfter = 0;
    const Entity resolved = scene.FindByIdentity(id);
    const bool destroyed = scene.DestroyEntity(parent);
    const bool allocationAttempted = Probe::failAfter.exchange(-1) != 0;

    CHECK(!allocationAttempted);
    CHECK(resolved == parent);
    CHECK(destroyed);
    CHECK(!scene.IsAlive(parent));
    CHECK(scene.IsAlive(child) && scene.IsAlive(grandchild));
    CHECK(!scene.FindByIdentity(id).IsValid());
    CHECK(scene.Get<Engine::Scene::Hierarchy>(child)->parent == Entity{});
    CHECK(scene.Get<Engine::Scene::Hierarchy>(grandchild)->parent == child);
}
