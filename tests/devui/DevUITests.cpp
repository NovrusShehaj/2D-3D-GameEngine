// DevUITests.cpp
//
// P19: headless DevUI tests on the deterministic fake platform. DevTools runs
// without a render device, so every panel executes and consumes input, but
// nothing is drawn. Input is injected as platform events (cursor, buttons,
// keys, characters) through the engine InputSystem, exactly as in a game.
//
// Widgets are located by their ImGui IDs, not by hard-coded pixel layouts:
// the test sweeps the cursor over a region until ImGui reports the expected
// item as hovered, then clicks it there.
#include "Engine/Assets/AssetManager.hpp"
#include "Engine/Assets/HotReload.hpp"
#include "Engine/Core/Log.hpp"
#include "Engine/Core/LogHistory.hpp"
#include "Engine/Core/Profiler.hpp"
#include "Engine/DevUI/DevTools.hpp"
#include "Engine/Input/InputSystem.hpp"
#include "Engine/Platform/Window.hpp"
#include "Engine/Scene/Scene.hpp"
#include "Engine/Scene/SceneSerializer.hpp"
#include "Engine/Tests/FakePlatform.hpp"

#include <GLFW/glfw3.h>
#include <imgui.h>
#include <imgui_internal.h>

#include <cstdint>
#include <cstdio>
#include <filesystem>
#include <fstream>
#include <functional>
#include <iostream>
#include <optional>
#include <string>
#include <system_error>

namespace {

int g_Failures = 0;

#define EXPECT(condition)                                                                          \
    do {                                                                                           \
        if (!(condition)) {                                                                        \
            ++g_Failures;                                                                          \
            std::cerr << "  FAIL " << __FILE__ << ':' << __LINE__ << ": " #condition "\n";         \
        }                                                                                          \
    } while (false)

struct Point {
    float x = 0.0f;
    float y = 0.0f;
};

class Harness {
  public:
    Harness() {
        Fake::Reset();
        Fake::winWidth = Fake::fbWidth = 1280;
        Fake::winHeight = Fake::fbHeight = 720;
        Engine::WindowConfig config;
        config.createOpenGLContext = false;
        ok = window.Create(config);
        input.emplace(window);
        tools.emplace(window, nullptr);
    }

    // One engine frame: platform events, input update, DevTools frame.
    void Frame(const std::function<void()> &events = {}) {
        input->BeginFrame();
        Fake::Cursor(window, static_cast<double>(cursor.x), static_cast<double>(cursor.y));
        if (events) {
            events();
        }
        input->Update();
        tools->BeginFrame(*input, 1.0f / 60.0f);
        if (panels) {
            panels();
        }
        tools->EndFrame(1280, 720);
    }

    void Press(int key) {
        Frame([&] { Fake::Key(window, key, GLFW_PRESS); });
        Frame([&] { Fake::Key(window, key, GLFW_RELEASE); });
    }

    void Click(Point point) {
        cursor = point;
        Frame();
        Frame([&] { Fake::MouseButton(window, GLFW_MOUSE_BUTTON_LEFT, GLFW_PRESS); });
        Frame([&] { Fake::MouseButton(window, GLFW_MOUSE_BUTTON_LEFT, GLFW_RELEASE); });
        Frame();
    }

    void Type(const std::string &text) {
        Frame([&] {
            for (const char c : text) {
                Fake::Character(window, static_cast<unsigned int>(c));
            }
        });
    }

    // Sweeps the cursor across [x0,x1]x[y0,y1] until `id` is hovered.
    std::optional<Point> Find(ImGuiID id, float x0, float x1, float y0, float y1,
                              float step = 3.0f) {
        for (float y = y0; y <= y1; y += step) {
            for (float x = x0; x <= x1; x += step) {
                cursor = {x, y};
                Frame();
                if (ImGui::GetCurrentContext()->HoveredId == id) {
                    return cursor;
                }
            }
        }
        return std::nullopt;
    }

    bool ok = false;
    Engine::Window window;
    std::optional<Engine::InputSystem> input;
    std::optional<Engine::DevUI::DevTools> tools;
    std::function<void()> panels;
    Point cursor{1270.0f, 710.0f};
};

ImGuiWindow *WindowNamed(const char *name) { return ImGui::FindWindowByName(name); }

ImGuiWindow *ChildOf(ImGuiWindow *parent, const char *childName) {
    if (parent == nullptr) {
        return nullptr;
    }
    const ImGuiID id = ImHashStr(childName, 0, parent->ID);
    char name[256];
    std::snprintf(name, sizeof(name), "%s/%s_%08X", parent->Name, childName, id);
    return ImGui::FindWindowByName(name);
}

ImGuiID IdIn(ImGuiWindow *window, const char *label) { return ImHashStr(label, 0, window->ID); }

ImGuiID IdInScope(ImGuiWindow *window, int scope, const char *label) {
    const ImGuiID seed = ImHashData(&scope, sizeof(scope), window->ID);
    return ImHashStr(label, 0, seed);
}

void TestVisibilityAndCapture() {
    Harness h;
    EXPECT(h.ok);
    Engine::DevUI::FrameReport report;
    h.panels = [&] { h.tools->ShowPerformance(report); };
    h.cursor = {40.0f, 60.0f}; // over where the panel will be
    h.Frame();
    EXPECT(!h.tools->IsVisible()); // hidden by default
    EXPECT(!h.tools->WantsMouse());
    EXPECT(!h.tools->WantsKeyboard());

    h.Press(GLFW_KEY_F1);
    EXPECT(h.tools->IsVisible());
    h.Frame();
    h.Frame();
    EXPECT(h.tools->WantsMouse()); // the cursor is over the Performance window
    h.cursor = {1270.0f, 710.0f};
    h.Frame();
    h.Frame();
    EXPECT(!h.tools->WantsMouse()); // empty space stays with the game
    EXPECT(h.tools->GetFrameHistorySize() > 0);
    EXPECT(h.tools->GetRenderedFrames() == 0); // headless: nothing drawn
    EXPECT(h.tools->GetLastDrawCalls() == 0);

    h.Press(GLFW_KEY_F1);
    EXPECT(!h.tools->IsVisible());
    h.cursor = {40.0f, 60.0f};
    h.Frame();
    EXPECT(!h.tools->WantsMouse());

    h.tools->SetToggleKey(Engine::Key::GraveAccent);
    h.Press(GLFW_KEY_F1);
    EXPECT(!h.tools->IsVisible());
    h.Press(GLFW_KEY_GRAVE_ACCENT);
    EXPECT(h.tools->IsVisible());
}

void TestInspectorEditAndSave() {
    using namespace Engine;
    Harness h;
    EXPECT(h.ok);
    Scene::Scene scene;
    const auto crate = scene.CreateEntity();
    scene.Add(crate, Scene::Tag{"crate"});
    scene.Add(crate, Scene::Transform3D{});
    const auto lamp = scene.CreateEntity();
    scene.Add(lamp, Scene::Tag{"lamp"});
    scene.Add(lamp, Scene::Transform2D{});

    int saves = 0;
    std::string saved;
    int edits = 0;
    const auto save = [&](std::string &error) {
        ++saves;
        return Scene::SceneSerializer::Save(scene, saved, error);
    };
    h.panels = [&] {
        if (h.tools->ShowSceneInspector(scene, "Scene", save)) {
            ++edits;
        }
    };
    h.tools->SetVisible(true);
    h.Frame();
    h.Frame();

    ImGuiWindow *root = WindowNamed("Scene");
    ImGuiWindow *list = ChildOf(root, "entities");
    EXPECT(root != nullptr && list != nullptr);
    if (root == nullptr || list == nullptr) {
        return;
    }
    const std::string label = "crate #" + std::to_string(crate.index);
    const auto crateRow =
        h.Find(IdInScope(list, static_cast<int>(crate.index), label.c_str()), list->Pos.x + 20.0f,
               list->Pos.x + 20.0f, list->Pos.y, list->Pos.y + list->Size.y, 2.0f);
    EXPECT(crateRow.has_value());
    if (!crateRow) {
        return;
    }
    h.Click(*crateRow);

    ImGuiWindow *components = ChildOf(root, "components");
    EXPECT(components != nullptr);
    if (components == nullptr) {
        return;
    }
    const auto tagField = h.Find(IdInScope(components, static_cast<int>(crate.index), "tag"),
                                 components->Pos.x + 30.0f, components->Pos.x + 30.0f,
                                 components->Pos.y, components->Pos.y + 60.0f, 2.0f);
    EXPECT(tagField.has_value());
    if (!tagField) {
        return;
    }
    h.Click(*tagField);
    EXPECT(h.tools->WantsKeyboard()); // a text field is active
    EXPECT(h.input->GetKeyboard().IsTextInputEnabled());
    h.Press(GLFW_KEY_END);
    h.Type("XY");
    h.Frame();
    h.Press(GLFW_KEY_ENTER);
    h.Frame();
    EXPECT(scene.Get<Scene::Tag>(crate)->name == "crateXY");
    EXPECT(edits >= 1);
    EXPECT(!h.tools->WantsKeyboard());
    EXPECT(!h.input->GetKeyboard().IsTextInputEnabled()); // released when editing ends
    EXPECT(scene.Get<Scene::Tag>(lamp)->name == "lamp");

    const float lineY = root->DC.CursorStartPos.y + ImGui::GetFontSize() * 0.5f;
    const auto saveButton =
        h.Find(IdIn(root, "Save"), root->Pos.x, root->Pos.x + root->Size.x, lineY, lineY);
    EXPECT(saveButton.has_value());
    if (!saveButton) {
        return;
    }
    h.Click(*saveButton);
    EXPECT(saves == 1);
    Scene::Scene reloaded;
    std::string error;
    EXPECT(Scene::SceneSerializer::Load(saved, reloaded, error));
    bool found = false;
    for (const auto entity : reloaded.GetEntities()) {
        const auto *tag = reloaded.Get<Scene::Tag>(entity);
        found = found || (tag != nullptr && tag->name == "crateXY");
    }
    EXPECT(found);

    // The "+ 3D" button adds an entity with a 3D transform.
    const auto addButton =
        h.Find(IdIn(root, "+ 3D"), root->Pos.x, root->Pos.x + root->Size.x, lineY, lineY);
    EXPECT(addButton.has_value());
    if (addButton) {
        h.Click(*addButton);
        EXPECT(scene.GetEntityCount() == 3);
    }
}

void TestOtherPanels() {
    using namespace Engine;
    Harness h;
    const Log::Level previous = Log::GetLevel();
    Log::SetLevel(Log::Level::Debug);
    Log::History history(64);
    history.Attach();
    Log::Info("devui log line");
    Log::Warning("devui warning line");

    const auto root = std::filesystem::temp_directory_path() / "gameengine-devui-panels";
    std::filesystem::create_directories(root);
    { std::ofstream(root / "watched.txt") << "x"; }
    Assets::AssetManager assets(nullptr, root);
    Assets::HotReloader reloader(assets);
    reloader.Watch(assets.Load<Assets::TextAsset>("watched.txt"));

    DevUI::DebugToggles toggles;
    DevUI::FrameReport report;
    report.has3D = true;
    report.drawCalls3D = 12;
    report.gpuAvailable = true;
    report.gpuMilliseconds = 1.25;
    Profiler::Reset();
    h.panels = [&] {
        ENGINE_PROFILE_SCOPE("DevUI test scope");
        h.tools->ShowPerformance(report);
        h.tools->ShowLog(history);
        h.tools->ShowHotReload(reloader);
        h.tools->ShowDebugToggles(toggles);
    };
    h.tools->SetVisible(true);
    for (int i = 0; i < 3; ++i) {
        Profiler::BeginFrame();
        h.Frame();
    }
    ImGuiWindow *debug = WindowNamed("Debug");
    EXPECT(debug != nullptr);
    EXPECT(WindowNamed("Log") != nullptr);
    EXPECT(WindowNamed("Hot reload") != nullptr);
    EXPECT(WindowNamed("Performance") != nullptr);
    if (debug != nullptr) {
        const auto colliders =
            h.Find(IdIn(debug, "3D colliders"), debug->Pos.x + 4.0f, debug->Pos.x + 40.0f,
                   debug->Pos.y, debug->Pos.y + debug->Size.y);
        EXPECT(colliders.has_value());
        if (colliders) {
            h.Click(*colliders);
            EXPECT(toggles.colliders3D);
            EXPECT(!toggles.colliders2D);
        }
        const auto pause = h.Find(IdIn(debug, "pause simulation"), debug->Pos.x + 4.0f,
                                  debug->Pos.x + 40.0f, debug->Pos.y, debug->Pos.y + debug->Size.y);
        EXPECT(pause.has_value());
        if (pause) {
            h.Click(*pause);
            EXPECT(toggles.pauseSimulation);
            h.Frame();
            h.Frame();
            const auto step =
                h.Find(IdIn(debug, "step"), debug->Pos.x, debug->Pos.x + debug->Size.x,
                       debug->Pos.y, debug->Pos.y + debug->Size.y);
            EXPECT(step.has_value());
            if (step) {
                h.Click(*step);
                EXPECT(toggles.stepOnce);
            }
        }
    }
    history.Detach();
    Log::SetLevel(previous);
    std::error_code ignored;
    std::filesystem::remove_all(root, ignored);
}

void TestContextsAreIndependent() {
    // Two tools keep separate ImGui contexts; destroying one leaves the other
    // usable (InputSystem is one per process, so both share it here).
    Harness h;
    Engine::DevUI::FrameReport report;
    h.panels = [&] { h.tools->ShowPerformance(report); };
    h.tools->SetVisible(true);
    h.Frame();
    {
        Engine::DevUI::DevTools other(h.window, nullptr);
        other.SetVisible(true);
        h.input->BeginFrame();
        h.input->Update();
        other.BeginFrame(*h.input, 1.0f / 60.0f);
        other.ShowPerformance(report);
        other.EndFrame(1280, 720);
        EXPECT(other.IsVisible());
    }
    h.cursor = {40.0f, 60.0f};
    h.Frame();
    h.Frame();
    EXPECT(h.tools->WantsMouse());
    EXPECT(WindowNamed("Performance") != nullptr);
}

} // namespace

int main() {
    TestVisibilityAndCapture();
    TestInspectorEditAndSave();
    TestOtherPanels();
    TestContextsAreIndependent();
    if (g_Failures == 0) {
        std::cout << "devui_tests=pass\n";
    }
    return g_Failures == 0 ? 0 : 1;
}
