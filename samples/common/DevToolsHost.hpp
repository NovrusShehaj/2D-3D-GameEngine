// DevToolsHost.hpp
//
// P19: shared wiring of the optional developer tools into a sample
// Application. With ENGINE_HAS_DEVUI (the sample links GameEngine::DevUI) it
// owns DevTools, the log history, a hot reloader and the debug toggles; without
// it, every member is an inline no-op, so shipping builds contain no ImGui code
// and no developer-tool behaviour.
//
// Per frame (main thread):
//   ProcessInput: host.BeginFrame(input, dt);   // masks input the tools consume
//   Update:       host.Poll(); ... host.Show(report, scene, save);
//   Render, last: host.EndFrame(framebufferWidth, framebufferHeight);
#pragma once

#include "Engine/Assets/AssetManager.hpp"
#include "Engine/Assets/HotReload.hpp"
#include "Engine/Core/LogHistory.hpp"
#include "Engine/Input/InputSystem.hpp"
#include "Engine/Platform/Window.hpp"
#include "Engine/Render/GpuTimer.hpp"

#if defined(ENGINE_HAS_DEVUI)
#include "Engine/DevUI/DevTools.hpp"
#endif

#include <cstdint>
#include <functional>
#include <memory>
#include <set>
#include <string>
#include <utility>

namespace Samples {

#if defined(ENGINE_HAS_DEVUI)

using FrameReport = Engine::DevUI::FrameReport;
using DebugToggles = Engine::DevUI::DebugToggles;

class DevToolsHost {
  public:
    static constexpr bool kAvailable = true;

    // Starts capturing log messages for the console (call before game startup
    // so its messages are kept; Initialize also does it).
    void CaptureLog() {
        if (!m_History.IsAttached()) {
            m_History.Attach();
        }
    }

    // Call once the GL context and the game's render device/assets exist.
    // `device` may be null (no rendering): then the host stays inactive.
    void Initialize(Engine::Window &window, Engine::Render::RenderDevice *device,
                    Engine::Assets::AssetManager *assets, bool visible = false) {
        CaptureLog();
        if (device == nullptr) {
            return;
        }
        m_Tools = std::make_unique<Engine::DevUI::DevTools>(window, device);
        m_Tools->SetVisible(visible);
        m_Gpu.Create(); // optional: without timer queries the panel says n/a
        if (assets != nullptr) {
            m_Reloader = std::make_unique<Engine::Assets::HotReloader>(*assets);
        }
    }

    void Shutdown() noexcept {
        m_Gpu.Destroy();
        m_Reloader.reset();
        m_Tools.reset();
        m_Watched.clear();
        m_History.Detach();
    }

    // Feeds the tools and hides consumed keyboard/mouse input from the game.
    void BeginFrame(Engine::InputSystem &input, float deltaSeconds) {
        if (!m_Tools) {
            return;
        }
        m_Gpu.Begin(); // spans this frame's GL work up to EndFrame
        m_Tools->BeginFrame(input, deltaSeconds);
        if (m_Tools->WantsKeyboard()) {
            input.GetKeyboard().OnFocusLost();
        }
        if (m_Tools->WantsMouse()) {
            input.GetMouse().OnFocusLost();
        }
    }

    // Watches a handle once (repeated calls with the same handle are ignored).
    template <typename T>
    void Watch(Engine::Assets::AssetHandle<T> handle,
               std::function<void(const typename Engine::Assets::Detail::NonDeduced<T>::Type &)>
                   onReloaded = {}) {
        if (!m_Reloader || !handle.IsValid()) {
            return;
        }
        const auto key = std::make_pair(handle.GetIndex(), handle.GetGeneration());
        if (m_Watched.insert(key).second) {
            m_Reloader->Watch(handle, std::move(onReloaded));
        }
    }
    Engine::Assets::HotReloader *GetReloader() noexcept { return m_Reloader.get(); }

    // Polls watched files every `interval` frames while the tools exist.
    void Poll(std::uint64_t interval = 15) {
        if (m_Reloader && ++m_PollFrame % interval == 0) {
            m_Reloader->Poll();
        }
    }

    void Show(const FrameReport &report, Engine::Scene::Scene *scene,
              const std::function<bool(std::string &)> &save = {}) {
        if (!m_Tools) {
            return;
        }
        FrameReport withGpu = report;
        if (!withGpu.gpuAvailable && m_Gpu.HasResult()) {
            withGpu.gpuAvailable = true;
            withGpu.gpuMilliseconds = m_Gpu.GetMilliseconds();
        }
        m_Tools->ShowPerformance(withGpu);
        m_Tools->ShowLog(m_History);
        if (scene != nullptr) {
            m_Tools->ShowSceneInspector(*scene, "Scene", save);
        }
        if (m_Reloader) {
            m_Tools->ShowHotReload(*m_Reloader);
        }
        m_Tools->ShowDebugToggles(m_Toggles);
    }

    void EndFrame(int framebufferWidth, int framebufferHeight) {
        m_Gpu.End(); // game work only; the overlay's own draws are excluded
        if (m_Tools) {
            m_Tools->EndFrame(framebufferWidth, framebufferHeight);
        }
    }

    // Fixed-step gate for the pause/step toggles: returns false to skip a tick.
    bool AllowTick() noexcept {
        if (!m_Toggles.pauseSimulation) {
            return true;
        }
        if (m_Toggles.stepOnce) {
            m_Toggles.stepOnce = false;
            return true;
        }
        return false;
    }

    DebugToggles &GetToggles() noexcept { return m_Toggles; }
    bool IsActive() const noexcept { return m_Tools != nullptr; }
    bool IsVisible() const noexcept { return m_Tools && m_Tools->IsVisible(); }

  private:
    Engine::Log::History m_History{512};
    Engine::Render::GpuTimer m_Gpu;
    std::unique_ptr<Engine::DevUI::DevTools> m_Tools;
    std::unique_ptr<Engine::Assets::HotReloader> m_Reloader;
    std::set<std::pair<std::uint32_t, std::uint32_t>> m_Watched;
    DebugToggles m_Toggles;
    std::uint64_t m_PollFrame = 0;
};

#else

struct FrameReport { // mirrors Engine::DevUI::FrameReport
    double gpuMilliseconds = 0.0;
    bool gpuAvailable = false;
    std::uint64_t drawCalls2D = 0;
    bool has3D = false;
    std::uint64_t drawCalls3D = 0, shadowDrawCalls3D = 0, triangles3D = 0;
    std::uint64_t visible3D = 0, culled3D = 0;
    double cpuRender3DMilliseconds = 0.0;
    double gpu3DMilliseconds = 0.0;
    bool gpu3DAvailable = false;
    std::uint64_t liveAssets = 0, liveVoices = 0, entities = 0, bodies2D = 0, bodies3D = 0;
};

struct DebugToggles {
    bool colliders2D = false;
    bool colliders3D = false;
    bool pauseSimulation = false;
    bool stepOnce = false;
};

// Shipping stand-in: no ImGui, no reloader, no log capture.
class DevToolsHost {
  public:
    static constexpr bool kAvailable = false;
    void CaptureLog() {}
    void Initialize(Engine::Window &, Engine::Render::RenderDevice *,
                    Engine::Assets::AssetManager *, bool = false) {}
    void Shutdown() noexcept {}
    void BeginFrame(Engine::InputSystem &, float) {}
    template <typename T>
    void
    Watch(Engine::Assets::AssetHandle<T>,
          std::function<void(const typename Engine::Assets::Detail::NonDeduced<T>::Type &)> = {}) {}
    Engine::Assets::HotReloader *GetReloader() noexcept { return nullptr; }
    void Poll(std::uint64_t = 15) {}
    void Show(const FrameReport &, Engine::Scene::Scene *,
              const std::function<bool(std::string &)> & = {}) {}
    void EndFrame(int, int) {}
    bool AllowTick() noexcept { return true; }
    DebugToggles &GetToggles() noexcept { return m_Toggles; }
    bool IsActive() const noexcept { return false; }
    bool IsVisible() const noexcept { return false; }

  private:
    DebugToggles m_Toggles;
};

#endif

} // namespace Samples
