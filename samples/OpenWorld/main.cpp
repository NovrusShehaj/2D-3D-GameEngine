// P25 OpenWorld sandbox: streamed terrain several kilometres across with a
// small town, a drivable car, an on-foot character with foot IK, lane traffic,
// behaviour-tree pedestrians, a day/night cycle with weather, clustered street
// lights, fog, environmental audio and a HUD. `--demo` runs the autopilot
// traversal (on foot and by car); `--verify-budgets` enforces the agreed
// 128 MiB streamed-payload ceiling and 2 ms main-thread streaming budget.
#include "Engine/Assets/AssetManager.hpp"
#include "Engine/Audio/AcousticOcclusion.hpp"
#include "Engine/Audio/AudioSystem.hpp"
#include "Engine/Core/Application.hpp"
#include "Engine/Memory/Memory.hpp"
#include "Engine/Render/RenderDevice.hpp"
#include "Engine/Render2D/Camera2D.hpp"
#include "Engine/Render2D/SpriteBatch.hpp"
#include "Engine/Render2D/TextRenderer.hpp"
#include "Engine/Render3D/Renderer3D.hpp"
#include "SandboxGame.hpp"
#include <algorithm>
#include <array>
#include <chrono>
#include <cmath>
#include <cstdint>
#include <cstdlib>
#if defined(__GLIBC__)
#include <malloc.h>
#endif
#include <fstream>
#include <iomanip>
#include <iostream>
#include <sstream>
#include <string>
#include <utility>
using namespace Engine;
namespace {
// Process memory for soak evidence (Linux /proc; 0 elsewhere): resident and
// peak resident set size in bytes.
std::pair<std::uint64_t, std::uint64_t> ProcessMemory() {
    std::ifstream status("/proc/self/status");
    std::string line;
    std::uint64_t rss = 0, peak = 0;
    while (std::getline(status, line)) {
        std::istringstream fields(line);
        std::string name;
        std::uint64_t kib = 0;
        fields >> name >> kib;
        if (name == "VmRSS:")
            rss = kib * 1024;
        else if (name == "VmHWM:")
            peak = kib * 1024;
    }
    return {rss, peak};
}
// Heap attribution for soak evidence (glibc 2.33+; 0 elsewhere): bytes allocated
// and bytes the allocator holds from the OS, across all arenas and mmaps. RSS
// growth with flat in-use bytes is allocator or driver retention, not a leak.
std::pair<std::uint64_t, std::uint64_t> HeapMemory() {
#if defined(__GLIBC__) && (__GLIBC__ > 2 || (__GLIBC__ == 2 && __GLIBC_MINOR__ >= 33))
    const struct mallinfo2 m = mallinfo2();
    return {std::uint64_t(m.uordblks + m.hblkhd), std::uint64_t(m.arena + m.hblkhd)};
#else
    return {0, 0};
#endif
}
struct Options {
    // Filesystem paths stay paths so generated locations (e.g. next to the
    // executable or under a non-ASCII user directory) are not narrowed.
    std::filesystem::path archive, cook, assetRoot, perfCsv, capture;
    int size = 128, width = 1280, height = 720, renderWidth = 1280, renderHeight = 720,
        captureEvery = 3;
    long long frames = 0;
    double seconds = 0, fps = 0;
    bool demo = false, loop = false, nullAudio = false, uncapped = false, verify = false,
         checkResources = false, skipWithoutDisplay = false;
    float hour = 17.5f, dayMinutes = 24;
};
const char *kUsage =
    "OpenWorld [options]\n"
    "  --archive PACK          cooked world (default: openworld-<size>.pack beside the binary,\n"
    "                          cooked on first use)\n"
    "  --cook PACK             cook the world archive and exit\n"
    "  --size CELLS            world width/depth in 32 m cells (default 128 = 4.1 km)\n"
    "  --demo                  autopilot: walk to the car, drive the highway loop, walk the "
    "shoulder\n"
    "  --loop                  with --demo: repeat laps until --seconds/--frames\n"
    "  --frames N, --seconds S stop after N frames / S seconds\n"
    "  --fps F | --uncapped    frame limiter / no cap (vsync off)\n"
    "  --hour H, --day-minutes M  start time and real minutes per game day\n"
    "  --render W H            internal render resolution (default 1280 720)\n"
    "  --null-audio            null mixer, no device\n"
    "  --verify-budgets        fail on >128 MiB streamed payloads or >2 ms streaming work\n"
    "  --perf-csv FILE         per-frame CPU/GPU/streaming CSV\n"
    "  --capture DIR [--capture-every N]  write PPM frames\n"
    "  --check-resources       fail if bodies, nav tiles, GPU objects, assets or voices leak\n"
    "  --skip-without-display  exit 77 when no display is available\n"
    "Keys: WASD move/drive, Shift run, Space jump/handbrake, E enter/exit car, Q/R turn camera,\n"
    "      gamepad: left stick, triggers, A, X, right stick. Esc quits.\n";
Options Parse(int argc, char **argv) {
    Options o;
    const auto value = [&](int &i) -> std::string {
        if (i + 1 >= argc)
            throw std::invalid_argument(std::string("missing value for ") + argv[i]);
        return argv[++i];
    };
    for (int i = 1; i < argc; ++i) {
        const std::string a = argv[i];
        if (a == "--archive")
            o.archive = value(i);
        else if (a == "--cook")
            o.cook = value(i);
        else if (a == "--size")
            o.size = std::stoi(value(i));
        else if (a == "--demo")
            o.demo = true;
        else if (a == "--loop")
            o.loop = true;
        else if (a == "--frames")
            o.frames = std::stoll(value(i));
        else if (a == "--seconds")
            o.seconds = std::stod(value(i));
        else if (a == "--fps")
            o.fps = std::stod(value(i));
        else if (a == "--uncapped")
            o.uncapped = true;
        else if (a == "--hour")
            o.hour = std::stof(value(i));
        else if (a == "--day-minutes")
            o.dayMinutes = std::stof(value(i));
        else if (a == "--render") {
            o.renderWidth = std::stoi(value(i));
            o.renderHeight = std::stoi(value(i));
        } else if (a == "--null-audio")
            o.nullAudio = true;
        else if (a == "--verify-budgets")
            o.verify = true;
        else if (a == "--perf-csv")
            o.perfCsv = value(i);
        else if (a == "--capture")
            o.capture = value(i);
        else if (a == "--capture-every")
            o.captureEvery = std::stoi(value(i));
        else if (a == "--check-resources")
            o.checkResources = true;
        else if (a == "--asset-root")
            o.assetRoot = value(i);
        else if (a == "--skip-without-display")
            o.skipWithoutDisplay = true;
        else if (a == "--help") {
            std::cout << kUsage;
            std::exit(0);
        } else
            throw std::invalid_argument("unknown option " + a + "\n" + kUsage);
    }
    if (o.size < 24 || o.size > 512 || o.renderWidth < 64 || o.renderHeight < 64 ||
        o.captureEvery < 1 || !(o.dayMinutes > 0))
        throw std::invalid_argument("invalid option value\n" + std::string(kUsage));
    return o;
}
Config MakeConfig(const Options &o) {
    Config c;
    c.title = "OpenWorld - GameEngine sandbox";
    c.width = std::size_t(o.width);
    c.height = std::size_t(o.height);
    c.fixedUpdateRate = 60;
    if (o.uncapped || o.fps > 0) {
        c.vsync = false;
        c.frameLimiter = o.fps > 0;
        c.frameLimitRate = o.fps > 0 ? o.fps : 60;
    }
    return c;
}
class SandboxApp final : public Application {
  public:
    explicit SandboxApp(Options o) : Application(MakeConfig(o)), m_Options(std::move(o)) {}
    bool clean = true;

  private:
    void Initialize() override {
        m_Assets = std::make_unique<Assets::AssetManager>(
            nullptr, m_Options.assetRoot.empty() ? Assets::AssetManager::ResolveRoot()
                                                 : m_Options.assetRoot);
        std::string error;
        if (!Render3D::GltfLoader::Load(*m_Assets, "openworld/models/walker.gltf", m_Walker, error))
            throw std::runtime_error("walker model: " + error);
        m_Device = std::make_unique<Render::RenderDevice>(GetWindow());
        if (!m_Batch.Create(*m_Device, 4096) || !m_Text.Create())
            throw std::runtime_error("HUD renderer initialization failed");
        m_Hud.SetVirtualResolution(640, 360);
        m_Hud.SetPosition({320, 180});
        m_Renderer =
            std::make_unique<Render3D::Renderer3D>(m_Options.renderWidth, m_Options.renderHeight);
        OpenWorld::SandboxOptions so;
        so.archive = m_Options.archive;
        so.widthCells = so.depthCells = m_Options.size;
        so.graphics = true;
        so.walker = &m_Walker;
        so.startHour = m_Options.hour;
        so.dayMinutes = m_Options.dayMinutes;
        m_Game = std::make_unique<OpenWorld::SandboxGame>(so);
        m_Game->SetAutopilot(m_Options.demo);
        m_Audio = std::make_unique<Audio::AudioSystem>(m_Options.nullAudio);
        for (const char *name : {"engine", "ambient", "rain", "step"})
            m_Clips.push_back(m_Assets->Load<Assets::AudioAsset>(std::string("openworld/audio/") +
                                                                 name + ".wav"));
        m_Engine = m_Audio->PlaySpatial(*m_Assets->Get(m_Clips[0]), {{}, 2, 120, 1},
                                        Audio::Bus::SFX, true);
        m_Ambient = m_Audio->Play(*m_Assets->Get(m_Clips[1]), Audio::Bus::Music, true);
        m_Rain = m_Audio->Play(*m_Assets->Get(m_Clips[2]), Audio::Bus::Music, true);
        const auto &l = m_Game->GetLayout();
        m_Audio->SetReverbZones(
            {{{float(l.TownMinX() + 128), float(l.TownLevel() + 10), float(l.TownMinZ() + 128)},
              {128, 30, 128},
              {.62f, .45f, .22f, 1, 1},
              24}});
        if (!m_Options.perfCsv.empty()) {
            m_Csv.open(m_Options.perfCsv);
            // Keep in step with the row written in Render (one value per column).
            m_Csv << "frame,cpu_ms,interval_ms,gpu_ms,step_ms,stream_ms,stream_world_ms,"
                     "stream_nav_ms,stream_cpu_ms,stream_bytes,draws,triangles,lights,culled,"
                     "occluded,peds_near,cars_near,mode,speed_mps,hour\n";
        }
        m_Start = std::chrono::steady_clock::now();
        m_Last = m_Start;
    }
    void ProcessInput(float) override {
        const auto &k = GetInputSystem().GetKeyboard();
        if (k.IsKeyJustPressed(Key::Escape))
            Close();
        const auto &pads = GetInputSystem();
        OpenWorld::SandboxInput in;
        const auto axis = [&](Key neg, Key pos) {
            return (k.IsKeyPressed(pos) ? 1.0f : 0.0f) - (k.IsKeyPressed(neg) ? 1.0f : 0.0f);
        };
        in.moveX = axis(Key::A, Key::D);
        in.moveY = axis(Key::S, Key::W);
        in.run = k.IsKeyPressed(Key::LeftShift);
        in.jump = k.IsKeyJustPressed(Key::Space);
        in.interact = k.IsKeyJustPressed(Key::E);
        in.throttle = std::max(0.0f, in.moveY) - (in.moveY < 0 ? 1.0f : 0.0f);
        in.steer = in.moveX;
        in.handBrake = k.IsKeyPressed(Key::Space) ? 1.0f : 0.0f;
        in.cameraTurn = axis(Key::Q, Key::R) * 1.8f;
        (void)pads;
        m_Input.moveX = in.moveX;
        m_Input.moveY = in.moveY;
        m_Input.run = in.run;
        m_Input.jump = m_Input.jump || in.jump;
        m_Input.interact = m_Input.interact || in.interact;
        m_Input.throttle = in.throttle;
        m_Input.steer = in.steer;
        m_Input.handBrake = in.handBrake;
        m_Input.cameraTurn = in.cameraTurn;
    }
    void FixedUpdate(float) override {
        m_Game->Step(m_Input);
        m_Input.jump = m_Input.interact = false; // edge-triggered
        const auto &t = m_Game->GetTelemetry();
        if (m_Options.verify && t.ticks > 60) {
            // Total streaming payloads: cells, navigation tiles and in-flight
            // navigation work (time is checked per rendered frame).
            if (t.streamBytes > 128u * 1024u * 1024u)
                throw std::runtime_error("streamed payload ceiling exceeded: " +
                                         std::to_string(t.streamBytes));
        }
        m_FrameStream += t.streamMilliseconds;
        m_FrameWorld += t.streamWorldMilliseconds;
        m_FrameNavigation += t.streamNavigationMilliseconds;
        m_FrameRebase += t.streamRebaseMilliseconds;
        m_FrameUpload += t.streamUploadMilliseconds;
        m_FrameUnload += t.streamUnloadMilliseconds;
        m_FrameUnloads += t.streamUnloads;
        m_FrameCpu += t.streamCpuMilliseconds;
        m_FrameSwitches[0] += t.streamVoluntarySwitches;
        m_FrameSwitches[1] += t.streamInvoluntarySwitches;
        m_FrameSwitches[2] += t.streamMinorFaults;
        m_FrameSwitches[3] += t.streamMajorFaults;
        m_FrameUploads += t.streaming.loads - m_LastLoads;
        m_LastLoads = t.streaming.loads;
        if (t.mode == OpenWorld::PlayerMode::OnFoot && t.speed > 1.5f &&
            (m_StepTimer += 1.0f / 60) > (t.speed > 4 ? .32f : .5f)) {
            m_StepTimer = 0;
            m_Steps.push_back(m_Audio->Play(*m_Assets->Get(m_Clips[3])));
            if (m_Steps.size() > 8) { // bounded: the null mixer never finishes one-shots
                m_Audio->Stop(m_Steps.front());
                m_Steps.erase(m_Steps.begin());
            }
        }
        if (t.laps != m_LastLap) {
            // Per-lap counters at the same autopilot point (soak evidence).
            m_LastLap = t.laps;
            std::cout
                << "lap=" << t.laps << " elapsed_s=" << std::fixed << std::setprecision(1)
                << std::chrono::duration<double>(std::chrono::steady_clock::now() - m_Start).count()
                << " ticks=" << t.ticks << " frames=" << m_FrameIndex << " bodies=" << t.bodies
                << " nav_tiles=" << t.navTiles << " resident_cells=" << t.streaming.residentCells
                << " gpu_objects=" << Render::RenderDevice::GetLiveResourceCount()
                << " assets=" << m_Assets->GetLiveAssetCount()
                << " voices=" << m_Audio->GetLiveVoiceCount() << " loads=" << t.streaming.loads
                << " unloads=" << t.streaming.unloads << " rebases=" << t.streaming.rebases
                << " peak_bytes=" << t.peakBytes << " peak_stream_ms=" << std::setprecision(3)
                << m_PeakStream << " walked=" << std::setprecision(0) << t.walked
                << " driven=" << t.driven << " recoveries=" << t.recoveries
                << " rss_bytes=" << ProcessMemory().first
                << " peak_rss_bytes=" << ProcessMemory().second
                << " heap_in_use_bytes=" << HeapMemory().first
                << " heap_reserved_bytes=" << HeapMemory().second << std::endl;
        }
        // Memory telemetry every simulated minute of play (3600 ticks).
        if (m_Options.loop && t.ticks % 3600 == 0) {
            const auto [rss, peak] = ProcessMemory();
            const auto [heapInUse, heapReserved] = HeapMemory();
            std::cout
                << "memory ticks=" << t.ticks << " elapsed_s=" << std::fixed << std::setprecision(0)
                << std::chrono::duration<double>(std::chrono::steady_clock::now() - m_Start).count()
                << " lap=" << t.laps << " rss_bytes=" << rss << " peak_rss_bytes=" << peak
                << " heap_in_use_bytes=" << heapInUse << " heap_reserved_bytes=" << heapReserved
                << " stream_bytes=" << t.streamBytes
                << " resident_cells=" << t.streaming.residentCells << " bodies=" << t.bodies
                << " nav_tiles=" << t.navTiles
                << " gpu_objects=" << Render::RenderDevice::GetLiveResourceCount()
                << " assets=" << m_Assets->GetLiveAssetCount()
                << " voices=" << m_Audio->GetLiveVoiceCount() << std::endl;
        }
        if (m_Options.demo && !m_Options.loop && t.laps >= 1)
            Close();
    }
    void Render() override {
        const auto frameStart = std::chrono::steady_clock::now();
        const int fbw = int(GetFramebufferWidth()), fbh = int(GetFramebufferHeight());
        if (fbw <= 0 || fbh <= 0)
            return;
        OpenWorld::SandboxGame::Frame frame;
        m_Game->BuildFrame(frame, GetInterpolationAlpha(),
                           float(m_Options.renderWidth) / float(m_Options.renderHeight));
        const auto &t = m_Game->GetTelemetry();
        if (std::abs(frame.sky.hours - m_SkyHours) > .05f ||
            std::abs(t.weather.cloudCover - m_SkyCloud) > .05f) {
            m_Renderer->SetEnvironment(16, Render3D::SkyRadiance(frame.sky, 16));
            m_SkyHours = frame.sky.hours;
            m_SkyCloud = t.weather.cloudCover;
        }
        const auto stats =
            m_Renderer->Render(frame.camera, frame.instances, frame.lighting, frame.settings);
        // The agreed budget is 2 ms of main-thread streaming work per frame:
        // sum every fixed tick run since the previous frame (catch-up included).
        const double frameStream = m_FrameStream, frameWorld = m_FrameWorld,
                     frameNavigation = m_FrameNavigation, frameRebase = m_FrameRebase,
                     frameUpload = m_FrameUpload, frameUnload = m_FrameUnload,
                     frameCpu = m_FrameCpu;
        const auto frameUploads = m_FrameUploads, frameUnloads = m_FrameUnloads;
        m_FrameStream = m_FrameWorld = m_FrameNavigation = m_FrameRebase = m_FrameUpload = 0;
        m_FrameUnload = m_FrameCpu = 0;
        m_FrameUploads = m_FrameUnloads = 0;
        const auto frameSwitches = m_FrameSwitches;
        m_FrameSwitches = {};
        m_PeakStream = std::max(m_PeakStream, frameStream);
        m_PeakStreamWait = std::max(m_PeakStreamWait, frameStream - frameCpu);
        m_PeakStreamCpu = std::max(m_PeakStreamCpu, frameCpu);
        // Budget: 2 ms of main-thread streaming work per frame. Work is the
        // thread's CPU time plus any time it blocked (a voluntary context
        // switch fails the frame on wall time). Wall-clock overruns whose only
        // off-CPU time is involuntary preemption by the OS are counted and
        // reported, not failed: the game cannot prevent them and they are not
        // streaming work. Without per-thread CPU time the check is wall-clock.
        const bool cpuKnown = frameCpu > 0;
        const bool preemptedOnly =
            cpuKnown && frameCpu <= 2 && frameSwitches[0] == 0 && frameSwitches[1] > 0;
        if (m_Options.verify && t.ticks > 60 && frameStream > 2) {
            std::ostringstream message;
            message << frameStream << " ms in one frame (world " << frameWorld << " incl. "
                    << frameUploads << " uploads " << frameUpload << ", " << frameUnloads
                    << " unloads " << frameUnload << " and rebase " << frameRebase
                    << ", navigation " << frameNavigation << "; thread CPU " << frameCpu
                    << " ms; tick " << t.ticks << "; streaming vcsw=" << frameSwitches[0]
                    << " ivcsw=" << frameSwitches[1] << " minflt=" << frameSwitches[2]
                    << " majflt=" << frameSwitches[3] << "; last upload: " << t.lastUpload << ')';
            if (!preemptedOnly)
                throw std::runtime_error("streaming hitch budget exceeded: " + message.str());
            ++m_PreemptedOverruns;
            std::cout << "streaming overrun from OS preemption (not streaming work): "
                      << message.str() << std::endl;
        }
        m_Renderer->Present(fbw, fbh);
        // Audio: listener, engine voice, weather, occlusion of the parked car.
        m_Audio->SetListener(frame.listener, frame.listenerForward);
        Audio::SpatialSettings engine{frame.engineSource, 2, 120, 1};
        m_Audio->SetSpatial(m_Engine, engine);
        m_Audio->SetVolume(Audio::Bus::Music, .55f);
        if (++m_OcclusionTicks % 15 == 0)
            m_Audio->SetOcclusion(m_Engine, t.mode == OpenWorld::PlayerMode::Driving ? 0 : .5f);
        m_Audio->SetVolume(Audio::Bus::SFX, .35f + .65f * frame.engineLoad);
        (void)m_Rain;
        (void)m_Ambient;
        // HUD.
        m_Device->SetViewport(0, 0, fbw, fbh);
        m_Hud.SetWindowSize(fbw, fbh);
        m_Batch.Begin(m_Hud);
        std::ostringstream line;
        const int hh = int(t.hours), mm = int((t.hours - float(hh)) * 60);
        line << std::setw(2) << std::setfill('0') << hh << ':' << std::setw(2) << mm << "  "
             << (t.weather.rain > .3f ? "RAIN" : (t.weather.cloudCover > .5f ? "CLOUDY" : "CLEAR"))
             << "  " << (t.mode == OpenWorld::PlayerMode::Driving ? "DRIVING " : "ON FOOT ")
             << std::setfill(' ') << int(t.speed * 3.6f) << " KM/H";
        Text(line.str(), {10, 10});
        std::ostringstream info;
        info << "CELLS " << t.streaming.residentCells << "  NAV " << t.navTiles << "  PEDS "
             << t.crowd.nearAgents << '/' << t.pedestrians << "  CARS " << t.traffic.nearCars << '/'
             << t.traffic.nearCars + t.traffic.midCars + t.traffic.farCars << "  LIGHTS "
             << stats.lights << "  GPU " << std::fixed << std::setprecision(1)
             << stats.gpuMilliseconds << " MS";
        Text(info.str(), {10, 22}, .9f);
        if (!m_Options.demo)
            Text("WASD MOVE/DRIVE  SHIFT RUN  SPACE JUMP/BRAKE  E CAR  Q/R CAMERA  ESC QUIT",
                 {10, 340}, .9f);
        else
            Text("AUTOPILOT DEMO", {10, 340}, .9f);
        m_Batch.End();
        if (!m_Options.capture.empty() && m_FrameIndex % std::uint64_t(m_Options.captureEvery) == 0)
            Capture();
        const auto now = std::chrono::steady_clock::now();
        if (m_Csv)
            m_Csv << m_FrameIndex << ','
                  << std::chrono::duration<double, std::milli>(now - frameStart).count() << ','
                  << std::chrono::duration<double, std::milli>(now - m_Last).count() << ','
                  << stats.gpuMilliseconds << ',' << t.stepMilliseconds << ',' << frameStream << ','
                  << frameWorld << ',' << frameNavigation << ',' << frameCpu << ',' << t.streamBytes
                  << ',' << stats.drawCalls << ',' << stats.triangles << ',' << stats.lights << ','
                  << stats.culled << ',' << stats.occlusionCulled << ',' << t.crowd.nearAgents
                  << ',' << t.traffic.nearCars << ',' << int(t.mode) << ',' << t.speed << ','
                  << t.hours << '\n';
        m_Last = now;
        ++m_FrameIndex;
        const double elapsed = std::chrono::duration<double>(now - m_Start).count();
        if ((m_Options.frames > 0 && m_FrameIndex >= std::uint64_t(m_Options.frames)) ||
            (m_Options.seconds > 0 && elapsed >= m_Options.seconds))
            Close();
    }
    void Text(const std::string &s, Vec2 at, float scale = 1) {
        m_Text.Draw(m_Batch, s, at + Vec2{1, 1}, {0, 0, 0, .7f}, scale, 10);
        m_Text.Draw(m_Batch, s, at, {1, 1, 1, 1}, scale, 11);
    }
    void Capture() {
        const auto rgba = m_Renderer->ReadPixels();
        char name[64];
        std::snprintf(name, sizeof(name), "frame-%06llu.ppm",
                      static_cast<unsigned long long>(m_Captured++));
        std::ofstream out(m_Options.capture / name, std::ios::binary);
        const int w = m_Renderer->GetWidth(), h = m_Renderer->GetHeight();
        out << "P6\n" << w << ' ' << h << "\n255\n";
        for (int y = h - 1; y >= 0; --y)
            for (int x = 0; x < w; ++x)
                out.write(
                    reinterpret_cast<const char *>(rgba.data() + std::size_t((y * w + x) * 4)), 3);
        if (!out)
            throw std::runtime_error("frame capture failed");
    }
    void Shutdown() override {
        const auto t = m_Game->GetTelemetry();
        std::cout << "openworld frames=" << m_FrameIndex << " ticks=" << t.ticks
                  << " laps=" << t.laps << " walked=" << std::fixed << std::setprecision(1)
                  << t.walked << " driven=" << t.driven << " loads=" << t.streaming.loads
                  << " rebases=" << t.streaming.rebases << " peak_bytes=" << t.peakBytes
                  << " recoveries=" << t.recoveries << " peak_stream_ms=" << std::setprecision(4)
                  << m_PeakStream << " peak_stream_cpu_ms=" << m_PeakStreamCpu
                  << " peak_stream_wait_ms=" << m_PeakStreamWait
                  << " preempted_overruns=" << m_PreemptedOverruns
                  << " hours=" << std::setprecision(2) << t.hours << '\n';
        const bool gameClean = m_Game->Shutdown();
        m_Game.reset();
        m_Audio->Stop(m_Engine);
        m_Audio->Stop(m_Ambient);
        m_Audio->Stop(m_Rain);
        for (auto step : m_Steps)
            m_Audio->Stop(step); // null-mixer voices never reach their end
        m_Audio->CollectFinished();
        const auto voices = m_Audio->GetLiveVoiceCount();
        m_Audio->Shutdown();
        for (auto clip : m_Clips)
            m_Assets->Release(clip);
        m_Clips.clear();
        m_Renderer.reset();
        m_Text.Destroy();
        m_Batch.Destroy();
        m_Device.reset();
        const auto gpu = Render::RenderDevice::GetLiveResourceCount();
        const auto assets = m_Assets->GetLiveAssetCount();
        std::cout << "shutdown sandbox_clean=" << gameClean << " GPU=" << gpu
                  << " assets=" << assets << " voices=" << voices << '\n';
        clean = gameClean && gpu == 0 && assets == 0 && voices == 0;
    }
    Options m_Options;
    std::unique_ptr<Assets::AssetManager> m_Assets;
    Render3D::ModelData m_Walker;
    std::unique_ptr<Render::RenderDevice> m_Device;
    Render2D::SpriteBatch m_Batch;
    Render2D::TextRenderer m_Text;
    Render2D::Camera2D m_Hud;
    std::unique_ptr<Render3D::Renderer3D> m_Renderer;
    std::unique_ptr<OpenWorld::SandboxGame> m_Game;
    std::unique_ptr<Audio::AudioSystem> m_Audio;
    std::vector<Assets::AssetHandle<Assets::AudioAsset>> m_Clips;
    Audio::VoiceId m_Engine = 0, m_Ambient = 0, m_Rain = 0;
    std::vector<Audio::VoiceId> m_Steps;
    OpenWorld::SandboxInput m_Input;
    float m_StepTimer = 0, m_SkyHours = -100, m_SkyCloud = -1;
    int m_OcclusionTicks = 0;
    double m_PeakStream = 0, m_FrameStream = 0, m_FrameWorld = 0, m_FrameNavigation = 0,
           m_FrameRebase = 0, m_FrameUpload = 0, m_FrameUnload = 0, m_FrameCpu = 0,
           m_PeakStreamWait = 0, // wall minus main-thread CPU (blocked/preempted)
        m_PeakStreamCpu = 0;
    std::uint64_t m_PreemptedOverruns = 0;
    std::uint64_t m_FrameUploads = 0, m_LastLoads = 0, m_FrameUnloads = 0;
    std::array<long, 4> m_FrameSwitches{}; // vcsw, ivcsw, minflt, majflt (diagnostic)
    std::uint64_t m_FrameIndex = 0, m_Captured = 0, m_LastLap = 0;
    std::ofstream m_Csv;
    std::chrono::steady_clock::time_point m_Start, m_Last;
};
} // namespace
int main(int argc, char **argv) {
#if defined(__linux__)
    // Mesa's threaded GL dispatch (glthread) makes the main thread wait whenever
    // the driver thread lags (full command batches, state queries); streamed
    // cell uploads then exceeded the 2 ms streaming budget. Run the driver on
    // the main thread, so upload driver work is done and measured where it is
    // issued, unless the user chose otherwise (e.g. mesa_glthread=true).
    setenv("mesa_glthread", "false", 0);
    std::cout << "driver mesa_glthread=" << std::getenv("mesa_glthread") << '\n';
#endif
    try {
        auto options = Parse(argc, argv);
        if (!options.cook.empty()) {
            const auto start = std::chrono::steady_clock::now();
            OpenWorld::Layout(options.size, options.size).CookArchive(options.cook);
            std::cout
                << "cooked " << options.size << 'x' << options.size << " cells to "
                << options.cook.u8string() << " in "
                << std::chrono::duration<double>(std::chrono::steady_clock::now() - start).count()
                << " s\n";
            return 0;
        }
        if (options.skipWithoutDisplay && !std::getenv("DISPLAY") &&
            !std::getenv("WAYLAND_DISPLAY")) {
            std::cout << "SKIP: no display\n";
            return 77;
        }
        if (options.archive.empty()) {
            const auto exe = std::filesystem::absolute(argv[0]).parent_path();
            options.archive = exe / ("openworld-" + std::to_string(options.size) + ".pack");
            if (!std::filesystem::exists(options.archive)) {
                std::cout << "cooking " << options.archive.u8string() << " (first run)...\n";
                OpenWorld::Layout(options.size, options.size).CookArchive(options.archive);
            }
        }
        SandboxApp app(options);
        app.Run();
        if (options.checkResources && !app.clean) {
            std::cerr << "resource leak detected\n";
            return 1;
        }
        return 0;
    } catch (const std::exception &e) {
        std::cerr << "OpenWorld: " << e.what() << '\n';
        return 1;
    }
}
