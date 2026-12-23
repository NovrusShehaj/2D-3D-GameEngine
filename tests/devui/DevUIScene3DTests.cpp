// DevUIScene3DTests.cpp
//
// P18/P19 (Gate B8): the DevUI scene inspector edits and saves the Lantern Yard
// level, and hot reload applies the saved file to the running game.
//
// The test copies the sample content to a temporary root, runs the real game
// library headless (render = false) on the fake platform, and drives the
// inspector with synthetic mouse/keyboard input exactly as a developer would:
// select the puzzle crate, drag its X position, press Save. The saved JSON is
// re-read from disk, HotReloader::Poll() rebuilds the level, and the running
// game reports the moved crate. An edit that would make the level unloadable
// (an unknown entity kind) is refused by Save and leaves the file untouched.
#include "DevUIHarness.hpp"
#include "LanternGame.hpp"

#include "Engine/Assets/AssetManager.hpp"
#include "Engine/Assets/HotReload.hpp"
#include "Engine/Scene/Scene.hpp"
#include "Engine/Scene/SceneSerializer.hpp"

#include <chrono>
#include <filesystem>
#include <fstream>
#include <iostream>
#include <iterator>
#include <stdexcept>
#include <string>
#include <system_error>

namespace {

using namespace DevUITest;

int g_Failures = 0;

#define EXPECT(condition)                                                                          \
    do {                                                                                           \
        if (!(condition)) {                                                                        \
            ++g_Failures;                                                                          \
            std::cerr << "  FAIL " << __FILE__ << ':' << __LINE__ << ": " #condition "\n";         \
        }                                                                                          \
    } while (false)

std::string ReadAll(const std::filesystem::path &path) {
    std::ifstream in(path, std::ios::binary);
    return {std::istreambuf_iterator<char>(in), std::istreambuf_iterator<char>()};
}

// X position of the first crate in a level scene (the puzzle crate in the shipped layout).
float CrateX(const Engine::Scene::Scene &scene, Engine::Scene::Entity *entity = nullptr) {
    for (const auto candidate : scene.GetEntities()) {
        const auto *tag = scene.Get<Engine::Scene::Tag>(candidate);
        const auto *transform = scene.Get<Engine::Scene::Transform3D>(candidate);
        if (tag != nullptr && transform != nullptr && tag->name == "crate") {
            if (entity != nullptr) {
                *entity = candidate;
            }
            return transform->position.x;
        }
    }
    return -1000.0f;
}

void Run() {
    const auto stamp = std::chrono::steady_clock::now().time_since_epoch().count();
    const auto root = std::filesystem::temp_directory_path() /
                      ("lantern-yard-devui-" + std::to_string(static_cast<long long>(stamp)));
    std::filesystem::create_directories(root);
    std::filesystem::copy(SCENE3D_ASSET_ROOT, root, std::filesystem::copy_options::recursive);
    const auto levelFile = root / "scene3d" / "level.scene.json";

    Harness h;
    EXPECT(h.ok);
    Lantern::GameOptions options;
    options.assetRoot = root;
    options.saveDirectory = root / "save";
    options.render = false;
    options.nullAudio = true;
    options.pauseOnFocusLoss = false;
    {
        Lantern::Game game(options);
        game.Initialize(h.window);
        game.FixedUpdate(Lantern::Game::kFixedStep); // title: backdrop level built
        Engine::Scene::Scene &definition = *game.GetLevelDefinition();
        Engine::Scene::Entity crate;
        const float originalX = CrateX(definition, &crate);
        EXPECT(crate.IsValid());
        EXPECT(game.GetPuzzleCratePosition().x == originalX);

        Engine::Assets::HotReloader reloader(*game.GetAssets());
        int reloads = 0;
        EXPECT(reloader.Watch(game.GetLevelSource(), [&](const Engine::Assets::TextAsset &text) {
            std::string error;
            if (!game.ReloadLevel(text.GetText(), error)) {
                throw std::runtime_error(error);
            }
            ++reloads;
        }));

        const auto save = [&game](std::string &error) { return game.SaveLevelDefinition(error); };
        h.panels = [&] { h.tools->ShowSceneInspector(definition, "Scene", save); };
        h.tools->SetVisible(true);
        h.Frame();
        h.Frame();

        ImGuiWindow *window = WindowNamed("Scene");
        ImGuiWindow *list = ChildOf(window, "entities");
        EXPECT(window != nullptr && list != nullptr);
        if (window == nullptr || list == nullptr) {
            return;
        }
        // 1. Select the crate in the entity list.
        const std::string label = "crate #" + std::to_string(crate.index);
        const auto row = h.Find(IdInScope(list, static_cast<int>(crate.index), label.c_str()),
                                list->Pos.x + 20.0f, list->Pos.x + 20.0f, list->Pos.y,
                                list->Pos.y + list->Size.y, 2.0f);
        EXPECT(row.has_value());
        if (!row) {
            return;
        }
        h.Click(*row);

        // 2. Drag the first component of its Transform3D position to the right.
        ImGuiWindow *components = ChildOf(window, "components");
        EXPECT(components != nullptr);
        if (components == nullptr) {
            return;
        }
        const int index = static_cast<int>(crate.index);
        const int first = 0;
        const ImGuiID scope = ImHashData(&index, sizeof(index), components->ID);
        const ImGuiID group = ImHashStr("position##3d", 0, scope);
        const ImGuiID positionX = ImHashStr("", 0, ImHashData(&first, sizeof(first), group));
        const auto field = h.Find(positionX, components->Pos.x + 20.0f, components->Pos.x + 20.0f,
                                  components->Pos.y, components->Pos.y + 140.0f, 2.0f);
        EXPECT(field.has_value());
        if (!field) {
            return;
        }
        h.Drag(*field, 40.0f); // 0.05 m per pixel
        const float editedX = CrateX(definition);
        EXPECT(editedX > originalX + 0.8f && editedX < originalX + 2.5f);
        EXPECT(game.GetPuzzleCratePosition().x == originalX); // not applied until saved

        // 3. Save writes the level file.
        const std::string before = ReadAll(levelFile);
        const float lineY = window->DC.CursorStartPos.y + ImGui::GetFontSize() * 0.5f;
        const auto saveButton = h.Find(IdIn(window, "Save"), window->Pos.x,
                                       window->Pos.x + window->Size.x, lineY, lineY);
        EXPECT(saveButton.has_value());
        if (!saveButton) {
            return;
        }
        h.Click(*saveButton);
        const std::string after = ReadAll(levelFile);
        EXPECT(after != before);
        Engine::Scene::Scene reread;
        std::string error;
        EXPECT(Engine::Scene::SceneSerializer::Load(after, reread, error));
        EXPECT(CrateX(reread) == editedX);

        // 4. Hot reload applies the saved file to the running game.
        std::error_code ignored;
        std::filesystem::last_write_time(
            levelFile, std::filesystem::file_time_type::clock::now() + std::chrono::seconds(5),
            ignored);
        EXPECT(reloader.Poll() == 1);
        EXPECT(reloads == 1);
        EXPECT(game.GetPuzzleCratePosition().x == editedX);
        // A successful load replaces the definition's contents and world, so
        // re-resolve the crate handle and select it again in the inspector.
        crate = {};
        EXPECT(CrateX(definition, &crate) == editedX);
        EXPECT(crate.IsValid());
        const int reloadedIndex = static_cast<int>(crate.index);
        const std::string reloadedLabel = "crate #" + std::to_string(crate.index);
        const auto reloadedRow =
            h.Find(IdInScope(list, reloadedIndex, reloadedLabel.c_str()), list->Pos.x + 20.0f,
                   list->Pos.x + 20.0f, list->Pos.y, list->Pos.y + list->Size.y, 2.0f);
        EXPECT(reloadedRow.has_value());
        if (!reloadedRow) {
            return;
        }
        h.Click(*reloadedRow);

        // 5. An unloadable edit (unknown kind) is refused and the file is kept.
        const auto tagField =
            h.Find(IdInScope(components, reloadedIndex, "tag"), components->Pos.x + 30.0f,
                   components->Pos.x + 30.0f, components->Pos.y, components->Pos.y + 60.0f, 2.0f);
        EXPECT(tagField.has_value());
        if (tagField) {
            h.Click(*tagField);
            h.Press(GLFW_KEY_END);
            h.Type("X");
            h.Press(GLFW_KEY_ENTER);
            EXPECT(definition.Get<Engine::Scene::Tag>(crate)->name == "crateX");
            h.Click(*saveButton); // the inspector's Save button
            EXPECT(ReadAll(levelFile) == after);
            std::string refusal;
            EXPECT(!game.SaveLevelDefinition(refusal));
            EXPECT(refusal.find("crateX") != std::string::npos);
        }
        h.panels = {};
        game.Shutdown();
    }
    std::filesystem::remove_all(root);
}

} // namespace

int main() {
    try {
        Run();
    } catch (const std::exception &exception) {
        std::cerr << "FAIL: unhandled exception: " << exception.what() << '\n';
        return 1;
    }
    if (g_Failures == 0) {
        std::cout << "devui_scene3d_tests=pass\n";
    }
    return g_Failures == 0 ? 0 : 1;
}
