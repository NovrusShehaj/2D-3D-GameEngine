// AssetTest.cpp
// P07: unit coverage for path sanitisation, generational handles, reference
// counting, JSON/text loaders, placeholders, and shutdown.
#include "Engine/Assets/AssetManager.hpp"
#include "Engine/Audio/AudioSystem.hpp"
#include "Engine/Core/Log.hpp"
#include "Engine/Render2D/TiledMap.hpp"
#include "TestFramework.hpp"

#include <chrono>
#include <cstdint>
#include <cstdlib>
#include <filesystem>
#include <fstream>
#include <iostream>
#include <iterator>
#include <string>
#include <string_view>
#include <system_error>
#include <vector>

namespace {
class TempDirectory {
  public:
    TempDirectory() {
        static std::uint64_t sequence = 0;
        const auto stamp = std::chrono::steady_clock::now().time_since_epoch().count();
        m_Path = std::filesystem::temp_directory_path() /
                 ("gameengine-assets-" + std::to_string(stamp) + '-' + std::to_string(sequence++));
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

bool WriteFile(const std::filesystem::path &path, std::string_view contents) {
    std::ofstream output(path, std::ios::binary);
    if (!output) {
        return false;
    }
    output.write(contents.data(), static_cast<std::streamsize>(contents.size()));
    return static_cast<bool>(output);
}

void TestTextCacheAndHandles() {
    TempDirectory temporary;
    REQUIRE(WriteFile(temporary.Get() / "hello.txt", "hello assets"));

    Engine::Assets::AssetManager manager(nullptr, temporary.Get());
    auto first = manager.Load<Engine::Assets::TextAsset>("hello.txt");
    REQUIRE(first.IsValid());
    auto *asset = manager.Get(first);
    REQUIRE(asset != nullptr);
    CHECK(!asset->IsPlaceholder());
    CHECK(asset->GetText() == "hello assets");
    CHECK(manager.GetReferenceCount(first) == 1);
    CHECK(manager.GetLiveAssetCount() == 1);

    auto second = manager.Load<Engine::Assets::TextAsset>("hello.txt");
    CHECK(first == second);
    CHECK(manager.GetReferenceCount(first) == 2);
    CHECK(manager.GetLiveAssetCount() == 1);

    CHECK(manager.Release(first));
    CHECK(manager.GetReferenceCount(second) == 1);
    CHECK(manager.Get(second) == asset);
    CHECK(manager.Release(second));
    CHECK(manager.GetLiveAssetCount() == 0);
    CHECK(manager.Get(first) == nullptr);
    CHECK(!manager.Release(second)); // Double release is rejected, not fatal.

    auto third = manager.Load<Engine::Assets::TextAsset>("hello.txt");
    REQUIRE(third.IsValid());
    CHECK(third != first);
    CHECK(manager.Get(first) == nullptr);
    CHECK(manager.Get(third) != nullptr);
    CHECK(manager.Unload(third));
    CHECK(manager.GetLiveAssetCount() == 0);
    CHECK(manager.Get(third) == nullptr);
    CHECK(!manager.Unload(third));

    auto unloadFirst = manager.Load<Engine::Assets::TextAsset>("hello.txt");
    auto unloadSecond = manager.Load<Engine::Assets::TextAsset>("hello.txt");
    REQUIRE(manager.GetReferenceCount(unloadFirst) == 2);
    CHECK(manager.Unload(unloadFirst));
    CHECK(manager.GetLiveAssetCount() == 0);
    CHECK(manager.Get(unloadSecond) == nullptr);
    CHECK(!manager.Release(unloadSecond));

    manager.Shutdown();
    CHECK(manager.GetLiveAssetCount() == 0);
}

void TestMissingPlaceholder() {
    TempDirectory temporary;
    Engine::Assets::AssetManager manager(nullptr, temporary.Get());
    auto handle = manager.Load<Engine::Assets::TextAsset>("missing.txt");
    REQUIRE(handle.IsValid());
    auto *asset = manager.Get(handle);
    REQUIRE(asset != nullptr);
    CHECK(asset->IsPlaceholder());
    CHECK(!asset->GetError().empty());
    CHECK(asset->GetText().empty());
    CHECK(manager.Release(handle));
    CHECK(manager.GetLiveAssetCount() == 0);
}

void TestPathSanitisation() {
    TempDirectory temporary;
    Engine::Assets::AssetManager manager(nullptr, temporary.Get());
    std::filesystem::path resolved;
    CHECK(manager.ResolvePath("sub/file.txt", resolved));
    CHECK(!manager.ResolvePath("", resolved));
    CHECK(!manager.ResolvePath("../outside.txt", resolved));
    CHECK(!manager.ResolvePath("sub/../../outside.txt", resolved));
    CHECK(!manager.ResolvePath("/etc/passwd", resolved));

    for (const char *path : {"../outside.txt", "sub/../../outside.txt", "/etc/passwd", ""}) {
        auto handle = manager.Load<Engine::Assets::TextAsset>(path);
        REQUIRE(handle.IsValid());
        auto *asset = manager.Get(handle);
        REQUIRE(asset != nullptr);
        CHECK(asset->IsPlaceholder());
        CHECK(!asset->GetError().empty());
        CHECK(manager.Release(handle));
    }

    // A symlink inside the root pointing outside must also be rejected.
    std::error_code error;
    std::filesystem::create_directories(temporary.Get() / "inside", error);
    const std::filesystem::path outside = temporary.Get().parent_path() / "outside-asset.txt";
    WriteFile(outside, "outside");
    std::filesystem::create_symlink(outside, temporary.Get() / "link.txt", error);
    if (!error) {
        CHECK(!manager.ResolvePath("link.txt", resolved));
        auto handle = manager.Load<Engine::Assets::TextAsset>("link.txt");
        REQUIRE(handle.IsValid());
        auto *asset = manager.Get(handle);
        REQUIRE(asset != nullptr);
        CHECK(asset->IsPlaceholder());
        CHECK(manager.Release(handle));
    }
    std::filesystem::remove(outside, error);
}

void TestJsonLoader() {
    TempDirectory temporary;
    const char *json = R"({
        "name": "hero",
        "nested": { "hp": 42, "alive": true },
        "items": ["sword", "shield"],
        "nothing": null
    })";
    REQUIRE(WriteFile(temporary.Get() / "data.json", json));

    Engine::Assets::AssetManager manager(nullptr, temporary.Get());
    auto handle = manager.Load<Engine::Assets::JsonAsset>("data.json");
    REQUIRE(handle.IsValid());
    auto *asset = manager.Get(handle);
    REQUIRE(asset != nullptr);
    CHECK(!asset->IsPlaceholder());
    CHECK(asset->IsValid());
    CHECK(asset->GetString("name") == "hero");
    CHECK(asset->GetNumber("nested.hp") == 42.0);
    CHECK(asset->GetBool("nested.alive"));
    CHECK(asset->GetString("items.1") == "shield");
    CHECK(asset->Has("nothing"));
    CHECK(asset->GetString("missing", "fallback") == "fallback");
    CHECK(manager.Release(handle));

    REQUIRE(WriteFile(temporary.Get() / "broken.json", "{ this is not json"));
    auto broken = manager.Load<Engine::Assets::JsonAsset>("broken.json");
    REQUIRE(broken.IsValid());
    auto *brokenAsset = manager.Get(broken);
    REQUIRE(brokenAsset != nullptr);
    CHECK(brokenAsset->IsPlaceholder());
    CHECK(!brokenAsset->IsValid());
    CHECK(!brokenAsset->GetError().empty());
    CHECK(manager.Release(broken));
}

// GetArraySize derives shape from the parser's recorded node kind, not from the
// presence of flattened descendant keys. These cases cover the arrays the old
// key scan counted incorrectly.
void TestJsonArrayShape() {
    Engine::Assets::JsonAsset document;
    std::string error;

    // Empty array: no child exists, but the node is still recorded as an array.
    REQUIRE(document.Parse(R"({"items": []})", error));
    CHECK(document.Has(""));
    CHECK(document.Has("items"));
    CHECK(document.IsArray("items"));
    CHECK(document.GetArraySize("items") == 0);

    // Array of empty objects: each element carries no scalar at all, so the old
    // flattened-key scan measured this as zero.
    REQUIRE(document.Parse(R"({"items": [{}, {}]})", error));
    CHECK(document.Has("items.0"));
    CHECK(document.Has("items.1"));
    CHECK(document.GetArraySize("items") == 2);

    // Mixed containers: every element occupies an index even when it contributes
    // no scalar of its own.
    REQUIRE(document.Parse(R"({"items": [[], [1], "text", 3, null, {}]})", error));
    CHECK(document.GetArraySize("items") == 6);

    // Nested arrays keep their own length independent of the parent's.
    REQUIRE(document.Parse(R"({"rows": [[{}, {}], [{}]]})", error));
    CHECK(document.GetArraySize("rows") == 2);
    CHECK(document.GetArraySize("rows.0") == 2);
    CHECK(document.GetArraySize("rows.1") == 1);

    // Non-array kinds report zero rather than a descendant count. Containers
    // are present even when they have no scalar leaf (Has asks node kinds).
    REQUIRE(document.Parse(R"({"obj": {"a": 1}, "empty": {}, "num": 5})", error));
    CHECK(document.Has("obj"));
    CHECK(document.Has("obj.a"));
    CHECK(document.Has("empty"));
    CHECK(document.Has("num"));
    CHECK(!document.Has("missing"));
    CHECK(!document.IsArray("obj"));
    CHECK(!document.IsArray("empty"));
    CHECK(!document.IsArray("num"));
    CHECK(document.GetArraySize("obj") == 0);
    CHECK(document.GetArraySize("num") == 0);
    CHECK(document.GetArraySize("missing") == 0);

    // A scalar string is a leaf: its characters are not counted as elements.
    REQUIRE(document.Parse(R"({"word": "abc"})", error));
    CHECK(document.GetArraySize("word") == 0);

    // Trailing elements with no scalars still extend the count.
    REQUIRE(document.Parse(R"({"items": [{}, {}, {}]})", error));
    CHECK(document.GetArraySize("items") == 3);
}

void TestTexturePlaceholderWithoutRenderer() {
    TempDirectory temporary;
    REQUIRE(WriteFile(temporary.Get() / "bad.png", "not a png"));
    Engine::Assets::AssetManager manager(nullptr, temporary.Get());
    auto handle = manager.Load<Engine::Assets::TextureAsset>("bad.png");
    REQUIRE(handle.IsValid());
    auto *asset = manager.Get(handle);
    REQUIRE(asset != nullptr);
    CHECK(asset->IsPlaceholder());
    CHECK(!asset->GetTexture().IsValid());
    CHECK(!asset->GetError().empty());
    CHECK(manager.Release(handle));
}

void TestShutdownInvalidatesHandles() {
    TempDirectory temporary;
    REQUIRE(WriteFile(temporary.Get() / "one.txt", "one"));
    REQUIRE(WriteFile(temporary.Get() / "two.json", "{\"value\": 1}"));
    Engine::Assets::AssetManager manager(nullptr, temporary.Get());
    auto text = manager.Load<Engine::Assets::TextAsset>("one.txt");
    auto json = manager.Load<Engine::Assets::JsonAsset>("two.json");
    REQUIRE(manager.Get(text) != nullptr);
    REQUIRE(manager.Get(json) != nullptr);
    CHECK(manager.GetLiveAssetCount() == 2);
    manager.Shutdown();
    CHECK(manager.GetLiveAssetCount() == 0);
    CHECK(manager.Get(text) == nullptr);
    CHECK(manager.Get(json) == nullptr);
    CHECK(manager.GetReferenceCount(text) == 0);
    CHECK(!manager.Release(text));
}
} // namespace

ENGINE_TEST(assets, json_array_shape_is_not_inferred_from_keys) { TestJsonArrayShape(); }
ENGINE_TEST(assets, text_cache_and_generational_handles) { TestTextCacheAndHandles(); }
ENGINE_TEST(assets, missing_asset_placeholder) { TestMissingPlaceholder(); }
ENGINE_TEST(assets, path_sanitisation_rejects_escape) { TestPathSanitisation(); }
ENGINE_TEST(assets, json_loader_and_corrupt_placeholder) { TestJsonLoader(); }
ENGINE_TEST(assets, texture_placeholder_without_renderer) {
    TestTexturePlaceholderWithoutRenderer();
}
ENGINE_TEST(assets, shutdown_invalidates_handles) { TestShutdownInvalidatesHandles(); }

// ---------------------------------------------------------------------------
// ENG-P0-003: typed, bounded JSON (F03/F08)
// ---------------------------------------------------------------------------

namespace {
using Engine::Assets::JsonAsset;

bool Parses(std::string_view text, const JsonAsset::Limits &limits = {}) {
    JsonAsset document;
    std::string error;
    const bool ok = document.Parse(text, error, limits);
    return ok && error.empty() && document.IsValid();
}

std::string Nested(std::size_t depth) { return std::string(depth, '[') + std::string(depth, ']'); }
} // namespace

ENGINE_TEST(assets, json_preserves_kinds_counts_and_empty_containers) {
    JsonAsset document;
    std::string error;
    REQUIRE(document.Parse(R"({"a":[],"b":{},"c":false,"d":null,"e":[1,null,3],
        "f":{"x.y":1,"z\\":2,"":3},"o":{"0":7},"s":"text"})",
                           error));
    CHECK(document.Has("a") && document.IsArray("a") && document.GetArraySize("a") == 0);
    CHECK(document.Has("b") && document.IsObject("b") && document.GetObjectSize("b") == 0);
    CHECK(document.GetKind("c") == JsonAsset::Kind::Bool && document.GetArraySize("c") == 0);
    CHECK(document.Has("d") && document.GetKind("d") == JsonAsset::Kind::Null);
    CHECK(document.GetArraySize("e") == 3);
    CHECK(document.GetKind("e.1") == JsonAsset::Kind::Null);
    CHECK(document.GetNumber("e.2") == 3.0);
    CHECK(document.GetKind("missing") == JsonAsset::Kind::Missing && !document.Has("missing"));
    CHECK(document.GetKind("") == JsonAsset::Kind::Object && document.GetObjectSize("") == 8);
    // An object with numeric keys is not an array.
    CHECK(document.GetArraySize("o") == 0 && document.GetNumber("o.0") == 7.0);
    // Wrong-kind reads fall back instead of converting.
    CHECK(document.GetNumber("s", -1.0) == -1.0 && document.GetString("e.0", "x") == "x");
    CHECK(!document.GetBool("c", true));
}

ENGINE_TEST(assets, json_paths_escape_keys_and_reject_bad_indices) {
    JsonAsset document;
    std::string error;
    REQUIRE(document.Parse(R"({"f":{"x.y":1,"z\\":2,"":3,"x":{"y":4}},"e":[10,11]})", error));
    CHECK(document.GetNumber("f.x\\.y") == 1.0);
    CHECK(document.GetNumber("f.x.y") == 4.0);
    CHECK(document.GetNumber("f." + JsonAsset::EscapeKey("z\\")) == 2.0);
    CHECK(JsonAsset::EscapeKey("a.b\\c") == "a\\.b\\\\c");
    CHECK(document.GetNumber("f.") == 3.0); // the empty key
    CHECK(document.GetKeys("f") == std::vector<std::string>({"", "x", "x.y", "z\\"}));
    CHECK(document.GetNumber("e.1") == 11.0);
    for (const char *bad : {"e.01", "e.2", "e.-1", "e.+1", "e.1x", "e.", "e.18446744073709551617",
                            "e.99999999999999999999999", "f.x\\"}) {
        CHECK(!document.Has(bad));
    }
}

ENGINE_TEST(assets, json_rejects_duplicates_trailing_content_and_overflow) {
    CHECK(!Parses(R"({"a":1,"a":2})"));
    CHECK(!Parses(R"({"a":1,"a":2})"));
    CHECK(!Parses(R"({"x":{"a":[],"a":{}}})"));
    CHECK(Parses(R"({"a":1,"A":2})"));
    CHECK(!Parses("{} x"));
    CHECK(!Parses("[1] [2]"));
    CHECK(!Parses(std::string_view("{}\0", 3)));
    CHECK(Parses("  {}  \n\t"));
    CHECK(!Parses(""));
    CHECK(!Parses("   "));
    CHECK(!Parses("1e999"));
    CHECK(!Parses("[-1e999]"));
    CHECK(Parses("[1e308, -1e308, 0, -0.5]"));

    // A failed parse leaves the asset invalid and empty, even after a success.
    JsonAsset document;
    std::string error;
    REQUIRE(document.Parse(R"({"keep":1})", error));
    CHECK(!document.Parse(R"({"keep":1,"keep":2})", error));
    CHECK(error.find("duplicate") != std::string::npos);
    CHECK(error.find("line 1") != std::string::npos);
    CHECK(!document.IsValid() && !document.Has("") && !document.Has("keep"));
}

ENGINE_TEST(assets, json_limits_hold_at_the_boundary) {
    // Depth: 128 nested containers are accepted, 129 are not.
    CHECK(Parses(Nested(128)));
    CHECK(!Parses(Nested(129)));
    JsonAsset document;
    std::string error;
    CHECK(!document.Parse(Nested(129), error) && error.find("depth") != std::string::npos);

    // Nodes: [1,2,3,4] is five values including the root.
    JsonAsset::Limits nodes;
    nodes.maxNodes = 5;
    CHECK(Parses("[1,2,3,4]", nodes));
    CHECK(!Parses("[1,2,3,4,5]", nodes));
    CHECK(!document.Parse("[1,2,3,4,5]", error, nodes) &&
          error.find("node budget") != std::string::npos);

    // Decoded bytes: a long string is charged against the budget.
    JsonAsset::Limits bytes;
    bytes.maxDecodedBytes = 4096;
    CHECK(Parses("[\"" + std::string(100, 'a') + "\"]", bytes));
    CHECK(!Parses("[\"" + std::string(5000, 'a') + "\"]", bytes));
    CHECK(!document.Parse("[\"" + std::string(5000, 'a') + "\"]", error, bytes) &&
          error.find("decoded budget") != std::string::npos);
}

ENGINE_TEST(assets, json_all_bundled_fixtures_parse_strictly) {
    std::size_t parsed = 0;
    for (const char *root : {"tests/assets", "samples"}) {
        for (const auto &entry : std::filesystem::recursive_directory_iterator(root)) {
            if (!entry.is_regular_file() || entry.path().extension() != ".json") {
                continue;
            }
            std::ifstream input(entry.path(), std::ios::binary);
            const std::string text((std::istreambuf_iterator<char>(input)),
                                   std::istreambuf_iterator<char>());
            JsonAsset document;
            std::string error;
            const bool ok = document.Parse(text, error);
            if (!ok) {
                std::cerr << "  fixture " << entry.path() << ": " << error << '\n';
            }
            CHECK(ok);
            ++parsed;
        }
    }
    CHECK(parsed >= 4);
}

// ---------------------------------------------------------------------------
// ENG-P2-001 (F06b): cache reuse, generation retention and owner checks
// ---------------------------------------------------------------------------

ENGINE_TEST(assets, cache_hits_never_read_or_decode_again) {
    TempDirectory temporary;
    REQUIRE(WriteFile(temporary.Get() / "a.txt", "alpha"));
    REQUIRE(WriteFile(temporary.Get() / "b.json", "{\"v\": 1}"));
    Engine::Assets::AssetManager manager(nullptr, temporary.Get());
    CHECK(manager.GetSourceReadCount() == 0);
    const auto first = manager.Load<Engine::Assets::TextAsset>("a.txt");
    const auto second = manager.Load<Engine::Assets::TextAsset>("./a.txt");
    CHECK(first == second && manager.GetReferenceCount(first) == 2);
    CHECK(manager.GetSourceReadCount() == 1);
    const auto json = manager.Load<Engine::Assets::JsonAsset>("b.json");
    const auto jsonAgain = manager.Load<Engine::Assets::JsonAsset>("b.json");
    CHECK(json == jsonAgain && manager.GetSourceReadCount() == 2);
    // A missing file is read (attempted) once; its placeholder is cached.
    const auto missing = manager.Load<Engine::Assets::TextAsset>("missing.txt");
    const auto missingAgain = manager.Load<Engine::Assets::TextAsset>("missing.txt");
    CHECK(missing == missingAgain && manager.GetSourceReadCount() == 3);
    // The same path as another type is a separate entry (and a separate read).
    const auto asJson = manager.Load<Engine::Assets::JsonAsset>("a.txt");
    REQUIRE(manager.Get(asJson) != nullptr);
    CHECK(manager.Get(asJson)->IsPlaceholder());
    CHECK(manager.GetSourceReadCount() == 4);
    REQUIRE(manager.Get(first) != nullptr);
    CHECK(manager.Get(first)->GetText() == "alpha");
    for (int i = 0; i < 2; ++i) {
        CHECK(manager.Release(first));
        CHECK(manager.Release(json));
        CHECK(manager.Release(missing));
    }
    CHECK(manager.Release(asJson));
    CHECK(manager.GetLiveAssetCount() == 0);
}

ENGINE_TEST(assets, stale_handles_never_alias_reused_slots) {
    TempDirectory temporary;
    REQUIRE(WriteFile(temporary.Get() / "one.txt", "one"));
    REQUIRE(WriteFile(temporary.Get() / "two.txt", "two"));
    Engine::Assets::AssetManager manager(nullptr, temporary.Get());

    // Release to zero, then reuse the slot for a different file.
    const auto one = manager.Load<Engine::Assets::TextAsset>("one.txt");
    CHECK(manager.Release(one));
    const auto two = manager.Load<Engine::Assets::TextAsset>("two.txt");
    CHECK(two.GetIndex() == one.GetIndex() && two != one);
    CHECK(manager.Get(one) == nullptr && !manager.Release(one) && !manager.Unload(one));
    REQUIRE(manager.Get(two) != nullptr);
    CHECK(manager.Get(two)->GetText() == "two");

    // The audit probe: Shutdown, then load into the same slot again. Before the
    // fix the old handle resolved to the new, unrelated text.
    manager.Shutdown();
    const auto again = manager.Load<Engine::Assets::TextAsset>("one.txt");
    CHECK(again.GetIndex() == two.GetIndex());
    CHECK(manager.Get(two) == nullptr);
    CHECK(manager.Get(one) == nullptr);
    CHECK(!manager.Release(two));
    REQUIRE(manager.Get(again) != nullptr);
    CHECK(manager.Get(again)->GetText() == "one");
    CHECK(manager.GetReferenceCount(again) == 1);
}

ENGINE_TEST(assets, handles_from_another_manager_are_rejected) {
    TempDirectory temporary;
    REQUIRE(WriteFile(temporary.Get() / "same.txt", "same"));
    Engine::Assets::AssetManager first(nullptr, temporary.Get());
    Engine::Assets::AssetManager second(nullptr, temporary.Get());
    CHECK(first.GetOwnerId() != second.GetOwnerId());
    const auto a = first.Load<Engine::Assets::TextAsset>("same.txt");
    const auto b = second.Load<Engine::Assets::TextAsset>("same.txt");
    CHECK(a.GetIndex() == b.GetIndex() && a.GetGeneration() == b.GetGeneration());
    CHECK(a != b);
    CHECK(second.Get(a) == nullptr && first.Get(b) == nullptr);
    CHECK(second.GetReferenceCount(a) == 0);
    CHECK(!second.Release(a) && !second.Unload(a));
    CHECK(second.GetReferenceCount(b) == 1 && first.GetReferenceCount(a) == 1);
    CHECK(first.Release(a) && second.Release(b));
}

ENGINE_TEST(assets, a_playing_voice_outlives_its_released_asset) {
    Engine::Assets::AssetManager manager(nullptr, "tests/assets");
    Engine::Audio::AudioSystem audio(true);
    const auto tone = manager.Load<Engine::Assets::AudioAsset>("audio/tone.wav");
    const auto *asset = manager.Get(tone);
    REQUIRE(asset != nullptr && !asset->IsPlaceholder());
    const auto voice = audio.Play(*asset, Engine::Audio::Bus::SFX, true);
    REQUIRE(audio.IsPlaying(voice));
    CHECK(manager.Release(tone));
    CHECK(manager.GetLiveAssetCount() == 0);
    // The voice keeps the encoded data alive through its own reference.
    const auto mixed = audio.Mix(4800);
    float energy = 0.0f;
    for (const float sample : mixed) {
        energy += sample * sample;
    }
    CHECK(energy > 0.0f && audio.IsPlaying(voice));
    // Reusing the slot does not revive the released handle.
    const auto other = manager.Load<Engine::Assets::TextAsset>("scene-v1.json");
    CHECK(other.GetIndex() == tone.GetIndex());
    CHECK(manager.Get(tone) == nullptr);
    CHECK(audio.Stop(voice));
    audio.Mix(256);
    CHECK(audio.GetLiveVoiceCount() == 0);
    CHECK(manager.Release(other));
}

// ---------------------------------------------------------------------------
// ENG-P0-005 (F08): validated Tiled maps
// ---------------------------------------------------------------------------

namespace {

struct MapSpec {
    std::string width = "3";
    std::string height = "2";
    std::string tileWidth = "16";
    std::string tilesets = R"([{"firstgid":1,"image":"tiles.png","columns":2,"tilecount":4,
                               "margin":0,"spacing":0,"tilewidth":16,"tileheight":16}])";
    std::string data = "[0,1,2,3,4,0]";
    std::string layerExtra;
    std::string object = R"({"name":"spawn","type":"spawn","x":1.5,"y":2,"width":3,"height":4,
                             "rotation":0})";
    std::string mapExtra;

    std::string Json() const {
        return R"({"orientation":"orthogonal","infinite":false,"width":)" + width +
               R"(,"height":)" + height + R"(,"tilewidth":)" + tileWidth +
               R"(,"tileheight":16,"tilesets":)" + tilesets + mapExtra +
               R"(,"layers":[{"name":"ground","type":"tilelayer","width":)" + width +
               R"(,"height":)" + height + R"(,"data":)" + data + layerExtra +
               R"(},{"name":"objects","type":"objectgroup","objects":[)" + object + "]}]}";
    }
};

bool LoadMap(const std::string &json, Engine::Render2D::TiledMap &map, std::string &error) {
    TempDirectory temporary;
    if (!WriteFile(temporary.Get() / "map.json", json)) {
        error = "could not write fixture";
        return false;
    }
    Engine::Assets::AssetManager assets(nullptr, temporary.Get());
    return Engine::Render2D::TiledLoader::Load(assets, "map.json", map, error);
}

} // namespace

ENGINE_TEST(assets, tiled_maps_are_validated_before_use) {
    Engine::Render2D::TiledMap map;
    std::string error;
    REQUIRE(LoadMap(MapSpec{}.Json(), map, error));
    CHECK(map.width == 3 && map.height == 2 && map.layers.size() == 2);
    CHECK(map.layers[0].data == std::vector<int>({0, 1, 2, 3, 4, 0}));
    CHECK(map.layers[1].objects.size() == 1 && map.layers[1].objects[0].x == 1.5f);
    const Engine::Render2D::TiledMap good = map;

    struct Case {
        const char *name;
        MapSpec spec;
        const char *expect;
    };
    std::vector<Case> cases;
    const auto add = [&cases](const char *name, const char *expect, auto mutate) {
        MapSpec spec;
        mutate(spec);
        cases.push_back({name, spec, expect});
    };
    add("fractional width", "width", [](MapSpec &m) { m.width = "2.5"; });
    add("zero width", "width", [](MapSpec &m) { m.width = "0"; });
    add("negative height", "height", [](MapSpec &m) { m.height = "-2"; });
    add("oversized width", "width", [](MapSpec &m) { m.width = "20000"; });
    add("huge width", "width", [](MapSpec &m) { m.width = "1e300"; });
    add("tile product", "width * height", [](MapSpec &m) {
        m.width = "16384";
        m.height = "16384";
    });
    add("string width", "width", [](MapSpec &m) { m.width = "\"3\""; });
    add("fractional tile size", "tilewidth", [](MapSpec &m) { m.tileWidth = "16.5"; });
    add("extra tileset", "exactly one", [](MapSpec &m) {
        m.tilesets = R"([{"firstgid":1,"image":"a.png","columns":2,"tilecount":4},
                        {"firstgid":5,"image":"b.png","columns":2,"tilecount":4}])";
    });
    add("no tileset", "exactly one", [](MapSpec &m) { m.tilesets = "[]"; });
    add("external tileset", "source",
        [](MapSpec &m) { m.tilesets = R"([{"firstgid":1,"source":"tiles.tsx"}])"; });
    add("tileset margin", "margin", [](MapSpec &m) {
        m.tilesets = R"([{"firstgid":1,"image":"a.png","columns":2,"tilecount":4,"margin":1}])";
    });
    add("tileset spacing", "spacing", [](MapSpec &m) {
        m.tilesets = R"([{"firstgid":1,"image":"a.png","columns":2,"tilecount":4,"spacing":2}])";
    });
    add("tileset tile size", "tilewidth", [](MapSpec &m) {
        m.tilesets = R"([{"firstgid":1,"image":"a.png","columns":2,"tilecount":4,"tilewidth":32}])";
    });
    add("fractional columns", "columns", [](MapSpec &m) {
        m.tilesets = R"([{"firstgid":1,"image":"a.png","columns":1.5,"tilecount":4}])";
    });
    add("flipped tile", "flags", [](MapSpec &m) { m.data = "[0,2147483649,2,3,4,0]"; });
    add("tile past the set", "tile id", [](MapSpec &m) { m.data = "[0,1,2,3,99,0]"; });
    add("negative tile", "data.0", [](MapSpec &m) { m.data = "[-1,1,2,3,4,0]"; });
    add("fractional tile", "data.2", [](MapSpec &m) { m.data = "[0,1,2.5,3,4,0]"; });
    add("short data", "exactly width * height", [](MapSpec &m) { m.data = "[0,1,2,3,4]"; });
    add("long data", "exactly width * height", [](MapSpec &m) { m.data = "[0,1,2,3,4,0,0]"; });
    add("encoded data", "encoded", [](MapSpec &m) {
        m.data = "\"AAAA\"";
        m.layerExtra = R"(,"encoding":"base64")";
    });
    add("infinite map", "infinite", [](MapSpec &m) { m.mapExtra = R"(,"chunked":1)"; });
    add("rotated object", "rotation",
        [](MapSpec &m) { m.object = R"({"name":"r","x":0,"y":0,"rotation":45})"; });
    add("object without x", "objects.0.x", [](MapSpec &m) { m.object = R"({"y":1})"; });
    add("negative object size", "width",
        [](MapSpec &m) { m.object = R"({"x":0,"y":0,"width":-4})"; });
    add("object not an object", "objects.0", [](MapSpec &m) { m.object = "7"; });

    for (const Case &item : cases) {
        std::string json = item.spec.Json();
        if (std::string(item.name) == "infinite map") {
            json.replace(json.find("\"infinite\":false"), 16, "\"infinite\":true");
        }
        Engine::Render2D::TiledMap target = good;
        std::string failure;
        const bool loaded = LoadMap(json, target, failure);
        CHECK(!loaded);
        const bool named = failure.find(item.expect) != std::string::npos &&
                           failure.find("map.json") != std::string::npos;
        CHECK(named);
        if (loaded || !named) {
            std::cerr << "  tiled case '" << item.name << "': " << failure << '\n';
        }
        // A rejected map never changes the caller's previous map.
        CHECK(target.width == good.width && target.layers.size() == good.layers.size() &&
              target.layers[0].data == good.layers[0].data);
    }

    // Every bundled map still loads under the strict rules.
    Engine::Assets::AssetManager samples(nullptr, "samples/Platformer2D/assets");
    for (const char *level : {"platformer/levels/level1.json", "platformer/levels/level2.json"}) {
        Engine::Render2D::TiledMap loaded;
        CHECK(Engine::Render2D::TiledLoader::Load(samples, level, loaded, error));
        CHECK(loaded.layers.size() == 4);
    }
    Engine::Assets::AssetManager fixtures(nullptr, "tests/assets");
    Engine::Render2D::TiledMap sample;
    CHECK(Engine::Render2D::TiledLoader::Load(fixtures, "sample-map.json", sample, error));
}

// ---------------------------------------------------------------------------
// P01-T01: asset paths are UTF-8 on every platform
// ---------------------------------------------------------------------------

namespace {

// U+6E2F, U+00E9 and U+8239 as UTF-8 bytes. On Windows, the first and last are
// outside every single-byte ANSI code page.
const std::string kHarbour = "\xe6\xb8\xaf";
const std::string kAcute = "\xc3\xa9";
const std::string kShip = "\xe8\x88\xb9";

struct SinkGuard {
    SinkGuard() = default;
    SinkGuard(const SinkGuard &) = delete;
    SinkGuard &operator=(const SinkGuard &) = delete;
    ~SinkGuard() { Engine::Log::ResetSink(); }
};

} // namespace

ENGINE_TEST(assets, utf8_paths_resolve_load_and_report) {
    TempDirectory temporary;
    const std::string folder = kHarbour + " " + kAcute;
    const std::string file = kShip + ".txt";
    const std::filesystem::path directory = temporary.Get() / std::filesystem::u8path(folder);
    std::error_code error;
    std::filesystem::create_directories(directory, error);
    REQUIRE(!error);
    REQUIRE(WriteFile(directory / std::filesystem::u8path(file), "unicode asset"));

    // Windows used to decode the relative path in the ANSI code page, so the file
    // was not found and its cache key was narrowed again.
    Engine::Assets::AssetManager manager(nullptr, temporary.Get());
    const std::string relative = folder + "/" + file;
    std::filesystem::path resolved;
    REQUIRE(manager.ResolvePath(relative, resolved));
    CHECK(resolved.filename().u8string() == file);
    auto first = manager.Load<Engine::Assets::TextAsset>(relative);
    REQUIRE(first.IsValid());
    REQUIRE(manager.Get(first) != nullptr);
    CHECK(!manager.Get(first)->IsPlaceholder());
    CHECK(manager.Get(first)->GetText() == "unicode asset");
    auto second = manager.Load<Engine::Assets::TextAsset>(relative);
    CHECK(first == second); // the UTF-8 cache key round-trips
    CHECK(manager.GetLiveAssetCount() == 1);
    CHECK(manager.Release(first));
    CHECK(manager.Release(second));
#if defined(_WIN32)
    // Windows names are UTF-16, so bytes that are not UTF-8 cannot name a file.
    CHECK(!manager.ResolvePath("bad\xff.txt", resolved));
#endif

    // A missing non-ASCII root is reported in UTF-8 (narrowing it threw on Windows).
    std::vector<std::string> warnings;
    SinkGuard guard;
    Engine::Log::SetSink([&warnings](Engine::Log::Level level, std::string_view message) {
        if (level == Engine::Log::Level::Warning) {
            warnings.emplace_back(message);
        }
    });
    Engine::Assets::AssetManager absent(nullptr,
                                        temporary.Get() / std::filesystem::u8path(kHarbour + "-x"));
    REQUIRE(warnings.size() == 1);
    CHECK(warnings[0].find(absent.GetRoot().u8string()) != std::string::npos);
}

ENGINE_TEST(assets, tiled_tileset_paths_join_as_utf8) {
    TempDirectory temporary;
    const std::filesystem::path directory = temporary.Get() / std::filesystem::u8path(kHarbour);
    std::error_code error;
    std::filesystem::create_directories(directory, error);
    REQUIRE(!error);
    const std::string image = kShip + " " + kAcute + ".png";
    MapSpec spec;
    spec.tilesets = R"([{"firstgid":1,"image":")" + image +
                    R"(","columns":2,"tilecount":4,"margin":0,"spacing":0,"tilewidth":16,)"
                    R"("tileheight":16}])";
    REQUIRE(WriteFile(directory / "map.json", spec.Json()));

    Engine::Assets::AssetManager assets(nullptr, temporary.Get());
    Engine::Render2D::TiledMap map;
    std::string message;
    REQUIRE(Engine::Render2D::TiledLoader::Load(assets, kHarbour + "/map.json", map, message));
    CHECK(map.tilesetImage == kHarbour + "/" + image);
}

// P2-003 follow-up: packaged content next to the executable must win over an
// unrelated ./assets tree in the caller's working directory; an explicit
// ENGINE_ASSET_ROOT still overrides both.
namespace {
std::filesystem::path CurrentExecutableDirectory() {
#if defined(_WIN32)
    char *program = nullptr;
    if (_get_pgmptr(&program) == 0 && program != nullptr && program[0] != '\0') {
        std::error_code error;
        const auto absolute = std::filesystem::absolute(program, error);
        return (error ? std::filesystem::path(program) : absolute).parent_path();
    }
#elif defined(__linux__)
    std::error_code error;
    const auto executable = std::filesystem::read_symlink("/proc/self/exe", error);
    if (!error) {
        return executable.parent_path();
    }
#endif
    return {};
}

void SetAssetRootEnvironment(const std::filesystem::path &value) {
#if defined(_WIN32)
    (void)_wputenv_s(L"ENGINE_ASSET_ROOT", value.c_str());
#else
    (void)setenv("ENGINE_ASSET_ROOT", value.c_str(), 1);
#endif
}

void UnsetAssetRootEnvironment() {
#if defined(_WIN32)
    (void)_wputenv_s(L"ENGINE_ASSET_ROOT", L"");
#else
    (void)unsetenv("ENGINE_ASSET_ROOT");
#endif
}
} // namespace

ENGINE_TEST(assets, resolve_root_prefers_executable_assets_to_working_directory) {
    const auto executable = CurrentExecutableDirectory();
    if (executable.empty()) {
        return;
    }
    std::wstring savedWindows;
    std::string savedOther;
    bool hadEnvironment = false;
#if defined(_WIN32)
    wchar_t *existing = nullptr;
    std::size_t existingLength = 0;
    if (_wdupenv_s(&existing, &existingLength, L"ENGINE_ASSET_ROOT") == 0 && existing != nullptr) {
        if (existing[0] != L'\0') {
            hadEnvironment = true;
            savedWindows = existing;
        }
        std::free(existing);
    }
#else
    if (const char *existing = std::getenv("ENGINE_ASSET_ROOT");
        existing != nullptr && existing[0] != '\0') {
        hadEnvironment = true;
        savedOther = existing;
    }
#endif
    const auto originalWorking = std::filesystem::current_path();
    TempDirectory working;
    std::error_code error;
    std::filesystem::create_directories(working.Get() / "assets", error);
    REQUIRE(!error);
    const auto executableAssets = executable / "assets";
    const bool createdExecutableAssets = !std::filesystem::exists(executableAssets);
    std::filesystem::create_directories(executableAssets, error);
    REQUIRE(!error);

    UnsetAssetRootEnvironment();
    std::filesystem::current_path(working.Get(), error);
    REQUIRE(!error);
    CHECK(std::filesystem::weakly_canonical(Engine::Assets::AssetManager::ResolveRoot()) ==
          std::filesystem::weakly_canonical(executableAssets));

    // An explicit override still wins over both executable-adjacent and cwd assets.
    TempDirectory configured;
    std::filesystem::create_directories(configured.Get() / "assets", error);
    REQUIRE(!error);
    SetAssetRootEnvironment(configured.Get());
    CHECK(std::filesystem::weakly_canonical(Engine::Assets::AssetManager::ResolveRoot()) ==
          std::filesystem::weakly_canonical(configured.Get()));

    std::filesystem::current_path(originalWorking, error);
    if (hadEnvironment) {
#if defined(_WIN32)
        SetAssetRootEnvironment(std::filesystem::path(savedWindows));
#else
        SetAssetRootEnvironment(std::filesystem::path(savedOther));
#endif
    } else {
        UnsetAssetRootEnvironment();
    }
    if (createdExecutableAssets) {
        std::filesystem::remove_all(executableAssets, error);
    }
}

ENGINE_TEST(assets, manifest_replacement_invalidates_changed_dependents_only) {
    using namespace Engine::Assets;
    TempDirectory product;
    auto root = std::filesystem::canonical(product.Get());
    auto file = root / "manifest.json";
    const std::string abc = "ba7816bf8f01cfea414140de5dae2223b00361a396177a9cb410ff61f20015ad";
    const std::string empty = "e3b0c44298fc1c149afbf4c8996fb92427ae41e4649b934ca495991b7852b855";
    auto entry = [](std::string id, std::string hash, std::string deps) {
        return "{\"id\":\"" + id + "\",\"path\":\"" + id + ".txt\",\"sha256\":\"" + hash +
               "\",\"required\":true,\"dependencies\":" + deps + "}";
    };
    auto write = [&](const std::string &hash) {
        return WriteFile(file, "{\"schema\":\"gameengine.asset_manifest.v1\",\"assets\":[" +
                                   entry("base", hash, "[]") + "," +
                                   entry("dependent", abc, "[\"base\"]") + "," +
                                   entry("stable", abc, "[]") + "]}");
    };
    REQUIRE(WriteFile(root / "base.txt", "abc"));
    REQUIRE(WriteFile(root / "dependent.txt", "abc"));
    REQUIRE(WriteFile(root / "stable.txt", "abc"));
    REQUIRE(write(abc));
    AssetManager manager(nullptr, root);
    std::string error;
    CHECK(!manager.ConfigureManifest(file, root, true, root, error));
    REQUIRE(manager.ConfigureManifest(file, root, true, {}, error));
    auto dependent = manager.LoadById<TextAsset>("dependent", error);
    auto stable = manager.LoadById<TextAsset>("stable", error);
    REQUIRE(manager.Get(dependent));
    REQUIRE(manager.Get(stable));
    REQUIRE(WriteFile(root / "base.txt", ""));
    CHECK(!manager.ConfigureManifest(file, root, true, {}, error));
    CHECK(manager.Get(dependent));
    REQUIRE(write(empty));
    REQUIRE(manager.ConfigureManifest(file, root, true, {}, error));
    CHECK(!manager.Get(dependent));
    CHECK(manager.Get(stable));
    CHECK(manager.Get(manager.LoadById<TextAsset>("dependent", error)));
}
