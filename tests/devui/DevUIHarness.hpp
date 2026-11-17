// DevUIHarness.hpp
//
// P19 test helper shared by the DevUI tests: a fake-platform window, the engine
// InputSystem and a headless DevTools instance driven frame by frame with
// synthetic cursor, button, key and character events. Widgets are located by
// their ImGui IDs (the cursor sweeps a region until ImGui reports the item as
// hovered), not by hard-coded pixel layouts.
#pragma once

#include "Engine/DevUI/DevTools.hpp"
#include "Engine/Input/InputSystem.hpp"
#include "Engine/Platform/Window.hpp"
#include "Engine/Tests/FakePlatform.hpp"

#include <GLFW/glfw3.h>
#include <imgui.h>
#include <imgui_internal.h>

#include <cstdio>
#include <functional>
#include <optional>
#include <string>

namespace DevUITest {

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

    // Presses at `from`, moves right by `dx` pixels over several frames, releases.
    void Drag(Point from, float dx) {
        cursor = from;
        Frame();
        Frame([&] { Fake::MouseButton(window, GLFW_MOUSE_BUTTON_LEFT, GLFW_PRESS); });
        for (int step = 1; step <= 8; ++step) {
            cursor = {from.x + dx * static_cast<float>(step) / 8.0f, from.y};
            Frame();
        }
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

inline ImGuiWindow *WindowNamed(const char *name) { return ImGui::FindWindowByName(name); }

inline ImGuiWindow *ChildOf(ImGuiWindow *parent, const char *childName) {
    if (parent == nullptr) {
        return nullptr;
    }
    const ImGuiID id = ImHashStr(childName, 0, parent->ID);
    char name[256];
    std::snprintf(name, sizeof(name), "%s/%s_%08X", parent->Name, childName, id);
    return ImGui::FindWindowByName(name);
}

inline ImGuiID IdIn(ImGuiWindow *window, const char *label) {
    return ImHashStr(label, 0, window->ID);
}

inline ImGuiID IdInScope(ImGuiWindow *window, int scope, const char *label) {
    const ImGuiID seed = ImHashData(&scope, sizeof(scope), window->ID);
    return ImHashStr(label, 0, seed);
}

} // namespace DevUITest
