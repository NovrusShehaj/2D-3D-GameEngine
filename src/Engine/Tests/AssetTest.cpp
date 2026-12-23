// AssetTest.cpp
// P07: unit coverage for path sanitisation, generational handles, reference
// counting, JSON/text loaders, placeholders, and shutdown.
#include "Engine/Assets/AssetManager.hpp"
#include "TestFramework.hpp"

#include <chrono>
#include <cstdint>
#include <filesystem>
#include <fstream>
#include <string>
#include <string_view>
#include <system_error>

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
