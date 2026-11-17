// DevTools.hpp
//
// P19: optional in-game developer tools built on Dear ImGui (target
// GameEngine::DevUI, CMake option ENGINE_BUILD_DEVUI). Shipping builds turn the
// option off; nothing in the engine library depends on this header, and no
// ImGui type appears in it.
//
// Panels: performance (frame-time graph, CPU scopes from Engine::Profiler,
// GPU time, draw calls, memory budgets, live resource counts), log console
// (Log::History), scene inspector with edit and save, hot-reload status, and
// debug toggles (collider drawing, simulation pause/step).
//
// Frame contract (main thread):
//   ProcessInput: devTools.BeginFrame(GetInputSystem(), dt);  then check
//                 WantsKeyboard()/WantsMouse() before feeding gameplay input.
//   Update/Render: call the Show* panels you need (no-ops while hidden).
//   Render, last:  devTools.EndFrame(framebufferWidth, framebufferHeight);
// F1 toggles visibility (SetToggleKey to change). While hidden, BeginFrame only
// checks the toggle key and nothing is drawn or captured. While visible,
// WantsMouse() is true when the cursor is over a tools window and
// WantsKeyboard() only while a widget is active (typing, dragging); there is no
// keyboard navigation, so gameplay keys keep working with the overlay open.
//
// Input comes from the engine InputSystem (keys, mouse, wheel, UTF-8 text);
// DevTools never installs platform callbacks. Drawing goes through the
// engine RenderDevice (own shader, buffers, and font texture, all counted by
// RenderDevice::GetLiveResourceCount). Pass a null device for headless use
// (tests): panels and input capture work, nothing is drawn. No imgui.ini or
// log file is written.
#pragma once

#include "Engine/Input/InputCodes.hpp"

#include <cstddef>
#include <cstdint>
#include <functional>
#include <memory>
#include <string>

namespace Engine {
class InputSystem;
class Window;
namespace Render {
class RenderDevice;
}
namespace Scene {
class Scene;
}
namespace Assets {
class HotReloader;
}
namespace Log {
class History;
}
} // namespace Engine

namespace Engine::DevUI {

// Game-supplied numbers for the performance panel (all optional).
struct FrameReport {
    // Whole-frame GPU time, e.g. from Render::GpuTimer (asynchronous: a few
    // frames old).
    double gpuMilliseconds = 0.0;
    bool gpuAvailable = false;
    std::uint64_t drawCalls2D = 0; // RenderDevice draw calls this frame
    bool has3D = false;            // Renderer3D::FrameStatistics below are valid
    std::uint64_t drawCalls3D = 0, shadowDrawCalls3D = 0, triangles3D = 0;
    std::uint64_t visible3D = 0, culled3D = 0;
    double cpuRender3DMilliseconds = 0.0;
    double gpu3DMilliseconds = 0.0; // Renderer3D's own GPU span
    bool gpu3DAvailable = false;
    std::uint64_t liveAssets = 0, liveVoices = 0, entities = 0, bodies2D = 0, bodies3D = 0;
};

struct DebugToggles {
    bool colliders2D = false;
    bool colliders3D = false;
    bool pauseSimulation = false;
    bool stepOnce = false; // set by the panel; the game clears it after one tick
};

class DevTools {
  public:
    // Creates the ImGui context and, with a device, the GPU resources (the
    // window's GL context must be current). Throws std::runtime_error if GPU
    // resources cannot be created.
    DevTools(Window &window, Render::RenderDevice *device);
    ~DevTools();

    DevTools(const DevTools &) = delete;
    DevTools &operator=(const DevTools &) = delete;

    void SetVisible(bool visible) noexcept { m_Visible = visible; }
    bool IsVisible() const noexcept { return m_Visible; }
    void SetToggleKey(Key key) noexcept { m_ToggleKey = key; }

    void BeginFrame(InputSystem &input, float deltaSeconds);
    bool WantsKeyboard() const noexcept;
    bool WantsMouse() const noexcept;

    void ShowPerformance(const FrameReport &report);
    void ShowLog(const Log::History &history);
    // `save` (optional) persists the scene; it returns false and fills the
    // error on failure. Returns true when the scene was edited this frame.
    bool ShowSceneInspector(Scene::Scene &scene, const std::string &title,
                            const std::function<bool(std::string &error)> &save = {});
    void ShowHotReload(const Assets::HotReloader &reloader);
    void ShowDebugToggles(DebugToggles &toggles);

    void EndFrame(int framebufferWidth, int framebufferHeight);

    std::uint64_t GetRenderedFrames() const noexcept { return m_RenderedFrames; }
    std::uint64_t GetLastDrawCalls() const noexcept { return m_LastDrawCalls; }
    // Frame times (milliseconds) kept for the graph, most recent last.
    std::size_t GetFrameHistorySize() const noexcept;

  private:
    struct Impl;
    std::unique_ptr<Impl> m_Impl;
    bool m_Visible = false;
    bool m_FrameActive = false;
    Key m_ToggleKey = Key::F1;
    std::uint64_t m_RenderedFrames = 0;
    std::uint64_t m_LastDrawCalls = 0;
};

} // namespace Engine::DevUI
