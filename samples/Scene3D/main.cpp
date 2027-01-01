// main.cpp
// P18: Lantern Yard executable (the Scene3D vertical slice). Interactive by
// default; replay, demo, soak, performance-capture, screenshot/video and
// resource-check modes support Release Gate B.
#include "LanternGame.hpp"
#include "PerformanceReport.hpp"

#include "DevToolsHost.hpp"

#include "Engine/Assets/AssetManager.hpp"
#include "Engine/Core/Application.hpp"
#include "Engine/Core/Log.hpp"
#include "Engine/Gameplay/SaveGame.hpp"
#include "Engine/Memory/Memory.hpp"
#include "Engine/Render/RenderDevice.hpp"
#include "Engine/Render3D/Renderer3D.hpp"

#include <algorithm>
#include <chrono>
#include <cstdint>
#include <cstdio>
#include <cstdlib>
#include <filesystem>
#include <fstream>
#include <iostream>
#include <stdexcept>
#include <string>
#include <vector>

namespace {

using Clock = std::chrono::steady_clock;

struct Options {
    bool nullAudio = false;
    // Paths stay paths: values built here (the replay save directory) must not
    // be narrowed to the Windows ANSI code page.
    std::filesystem::path replay;
    bool demo = false;
    bool loop = false;
    std::filesystem::path record;
    long long frames = 0;
    double seconds = 0.0;
    std::filesystem::path saveDirectory;
    std::filesystem::path assetRoot;
    double fps = 0.0;
    bool uncapped = false;
    std::filesystem::path perfCsv;
    std::filesystem::path perfReport;
    std::string video;
    bool exitOnVictory = false;
    bool exactHash = false;
    bool checkResources = false;
    std::size_t width = 1280;
    std::size_t height = 720;
    bool fullscreen = false;
    bool skipWithoutDisplay = false;
    bool devui = false;
    std::filesystem::path screenshotDir;
    long long screenshotEvery = 0;
};

const char *const kUsage =
    "Usage: Scene3D [options]\n"
    "  --null-audio            use the null mixer (no audio device)\n"
    "  --replay FILE           drive the game from an action recording\n"
    "  --demo                  replay the bundled demo (assets/scene3d/demo.rec)\n"
    "  --loop                  with a replay: restart from the title after victory\n"
    "  --record FILE           write the consumed input as a recording on exit\n"
    "  --frames N, --seconds S stop after N rendered frames / S seconds\n"
    "  --fps F                 cap rendering at F frames/s (vsync off)\n"
    "  --uncapped              vsync off, no frame cap\n"
    "  --perf-csv FILE         per-frame CPU/interval/GPU/draw-call CSV and a summary\n"
    "  --perf-report FILE      B7 JSON: interval, CPU/GPU, framebuffer, driver, outcome\n"
    "  --exit-on-victory       quit 1 s after victory; with a replay, verify victory\n"
    "  --exact-hash            with a replay, also require the recorded owner-host hash\n"
    "  --video FILE.mp4        pipe rendered frames to ffmpeg (POSIX)\n"
    "  --check-resources       nonzero exit if GPU/assets/voices/memory leak\n"
    "  --save-dir DIR          save directory (default: per-user data)\n"
    "  --asset-root DIR        content root (default: ENGINE_ASSET_ROOT, exe/assets, ./assets)\n"
    "  --size WxH, --fullscreen\n"
    "  --skip-without-display  exit 77 (CTest skip) when no display is available\n"
    "  --screenshots DIR N     write a lossless PPM of every Nth rendered frame\n"
    "  --devui                 start with the developer tools open (DevUI builds; F1 toggles)\n";

Options Parse(int argc, char **argv) {
    Options options;
    const auto value = [&](int &i, const char *name) -> std::string {
        if (i + 1 >= argc) {
            throw std::invalid_argument(std::string(name) + " needs a value\n" + kUsage);
        }
        return argv[++i];
    };
    for (int i = 1; i < argc; ++i) {
        const std::string arg = argv[i];
        if (arg == "--null-audio") {
            options.nullAudio = true;
        } else if (arg == "--replay") {
            options.replay = value(i, "--replay");
        } else if (arg == "--demo") {
            options.demo = true;
        } else if (arg == "--loop") {
            options.loop = true;
        } else if (arg == "--record") {
            options.record = value(i, "--record");
        } else if (arg == "--frames") {
            options.frames = std::stoll(value(i, "--frames"));
        } else if (arg == "--seconds") {
            options.seconds = std::stod(value(i, "--seconds"));
        } else if (arg == "--save-dir") {
            options.saveDirectory = value(i, "--save-dir");
        } else if (arg == "--asset-root") {
            options.assetRoot = value(i, "--asset-root");
        } else if (arg == "--fps") {
            options.fps = std::stod(value(i, "--fps"));
        } else if (arg == "--uncapped") {
            options.uncapped = true;
        } else if (arg == "--perf-csv") {
            options.perfCsv = value(i, "--perf-csv");
        } else if (arg == "--perf-report") {
            options.perfReport = value(i, "--perf-report");
        } else if (arg == "--video") {
            options.video = value(i, "--video");
        } else if (arg == "--exit-on-victory") {
            options.exitOnVictory = true;
        } else if (arg == "--exact-hash") {
            options.exactHash = true;
        } else if (arg == "--check-resources") {
            options.checkResources = true;
        } else if (arg == "--screenshots") {
            options.screenshotDir = value(i, "--screenshots");
            options.screenshotEvery = std::stoll(value(i, "--screenshots"));
        } else if (arg == "--skip-without-display") {
            options.skipWithoutDisplay = true;
        } else if (arg == "--fullscreen") {
            options.fullscreen = true;
        } else if (arg == "--devui") {
            if (!Samples::DevToolsHost::kAvailable) {
                Engine::Log::Warning("[lantern] --devui ignored: built without ENGINE_BUILD_DEVUI");
            }
            options.devui = true;
        } else if (arg == "--size") {
            const std::string size = value(i, "--size");
            const auto x = size.find('x');
            if (x == std::string::npos) {
                throw std::invalid_argument("--size expects WxH");
            }
            options.width = static_cast<std::size_t>(std::stoul(size.substr(0, x)));
            options.height = static_cast<std::size_t>(std::stoul(size.substr(x + 1)));
        } else if (arg == "--help" || arg == "-h") {
            std::cout << kUsage;
            std::exit(0);
        } else {
            throw std::invalid_argument("unknown option " + arg + "\n" + kUsage);
        }
    }
    if (options.fps < 0.0 || options.frames < 0 || options.seconds < 0.0) {
        throw std::invalid_argument("negative limits are invalid");
    }
    return options;
}

Engine::Config MakeConfig(const Options &options) {
    Engine::Config config;
    config.title = "Lantern Yard - GameEngine 3D slice";
    config.width = options.width;
    config.height = options.height;
    config.fullscreen = options.fullscreen;
    config.fixedUpdateRate = 60.0;
    if (options.uncapped || options.fps > 0.0) {
        config.vsync = false;
        config.frameLimiter = options.fps > 0.0;
        config.frameLimitRate = options.fps > 0.0 ? options.fps : 60.0;
    }
    return config;
}

class LanternApp final : public Engine::Application {
  public:
    LanternApp(const Options &options, const Engine::ActionRecording *replay)
        : Application(MakeConfig(options)), m_Options(options),
          m_Game(MakeGameOptions(options, replay)) {}

    void Initialize() override {
        const bool live = !m_Options.demo && m_Options.replay.empty();
        if (live) {
            m_Dev.CaptureLog();
        }
        m_Game.Initialize(GetWindow());
        if (!m_Options.perfReport.empty()) {
            m_Performance.vsync = m_Config.vsync;
            m_Performance.frameLimiterFps = m_Config.frameLimiter ? m_Config.frameLimitRate : 0.0;
            m_Performance.requested = {m_Options.width, m_Options.height};
            if (auto *device = m_Game.GetDevice()) {
                m_Performance.renderer = device->GetRendererInfo();
            }
        }
        // P19: developer tools only in ENGINE_BUILD_DEVUI builds, never in replays.
        if (live) {
            m_Dev.Initialize(GetWindow(), m_Game.GetDevice(), m_Game.GetAssets(), m_Options.devui);
            // Saving the level from the inspector (or editing the JSON in any
            // editor) reloads it in place, keeping progress.
            m_Dev.Watch(m_Game.GetLevelSource(), [this](const Engine::Assets::TextAsset &text) {
                std::string error;
                if (!m_Game.ReloadLevel(text.GetText(), error)) {
                    throw std::runtime_error(error);
                }
            });
        }
        m_Start = Clock::now();
        m_LastFrame = m_Start;
    }

    void ProcessInput(float dt) override {
        m_FrameStart = Clock::now();
        m_Dev.BeginFrame(GetInputSystem(), dt);
        m_Game.ProcessInput(GetInputSystem());
    }
    void FixedUpdate(float dt) override {
        if (m_Dev.AllowTick()) {
            m_Game.FixedUpdate(dt);
        }
    }
    void Update(float dt) override {
        m_Game.Update(dt);
        UpdateDevTools();
        if (m_Game.WantsQuit()) {
            Close();
        }
        if (m_Options.frames > 0 && m_Frames + 1 >= m_Options.frames) {
            Close();
        }
        if (m_Options.seconds > 0.0 &&
            std::chrono::duration<double>(Clock::now() - m_Start).count() >= m_Options.seconds) {
            Close();
        }
    }
    void Render() override {
        m_Game.Render(GetFramebufferWidth(), GetFramebufferHeight(), GetInterpolationAlpha());
        m_Dev.EndFrame(static_cast<int>(GetFramebufferWidth()),
                       static_cast<int>(GetFramebufferHeight()));
        const auto end = Clock::now();
        ++m_Frames;
        if (!m_Options.perfCsv.empty() || !m_Options.perfReport.empty()) {
            Sample sample;
            sample.cpu = std::chrono::duration<double, std::milli>(end - m_FrameStart).count();
            sample.interval =
                std::chrono::duration<double, std::milli>(m_FrameStart - m_LastFrame).count();
            Lantern::Performance::Observation observation;
            observation.cpu = sample.cpu;
            observation.interval = sample.interval;
            observation.framebuffer = {GetFramebufferWidth(), GetFramebufferHeight()};
            if (const auto *stats = m_Game.GetRenderStatistics()) {
                observation.rendererFrame = stats->frameIndex;
                observation.gpuFrame = stats->gpuSampleFrameIndex;
                observation.gpu = stats->gpuTimeAvailable ? stats->gpuMilliseconds : -1.0;
                sample.gpu = stats->gpuTimeAvailable ? stats->gpuMilliseconds : -1.0;
                sample.draws = stats->drawCalls + stats->shadowDrawCalls + stats->postDrawCalls;
                sample.triangles = stats->triangles;
            }
            if (!m_Options.perfCsv.empty()) {
                m_Samples.push_back(sample);
            }
            if (!m_Options.perfReport.empty()) {
                m_Performance.Add(observation);
            }
        }
        m_LastFrame = m_FrameStart;
        CaptureFrame();
        CaptureScreenshot();
    }
    void OnWindowEvent(const Engine::WindowEvent &event) override { m_Game.OnWindowEvent(event); }

    void Shutdown() override {
#if !defined(_WIN32)
        if (m_Video != nullptr) {
            pclose(m_Video);
            m_Video = nullptr;
            std::cout << "video " << m_VideoWidth << "x" << m_VideoHeight
                      << " skipped_frames=" << m_VideoSkipped << '\n';
        }
#endif
        m_Dev.Shutdown();
        if (!m_Options.perfReport.empty()) {
            const auto &stats = m_Game.GetStats();
            m_Performance.victory = stats.victory || stats.restarts > 0;
            m_Performance.hash = Lantern::HashToHex(m_Game.GetHash());
        }
        m_Final = m_Game.Shutdown();
        if (!m_Options.record.empty()) {
            Engine::ActionRecording recording = m_Game.GetRecording();
            recording.SetMetadata("hash", Lantern::HashToHex(m_Game.GetHash()));
            recording.SetMetadata("ticks", std::to_string(m_Game.GetTick()));
            std::string error;
            if (!Engine::Gameplay::WriteFileAtomic(m_Options.record, recording.Serialize(),
                                                   error)) {
                Engine::Log::Error("[lantern] could not write recording: ", error);
            }
        }
        WritePerformance();
    }

    const Lantern::Game &GetGame() const { return m_Game; }
    const Lantern::ResourceReport &GetFinalResources() const { return m_Final; }
    long long GetFrames() const { return m_Frames; }

    std::string GetPerformanceReport() const { return m_Performance.ToJson(); }

  private:
    struct Sample {
        double cpu = 0.0, interval = 0.0, gpu = -1.0;
        std::uint64_t draws = 0, triangles = 0;
    };

    void UpdateDevTools() {
        if (!m_Dev.IsActive()) {
            return;
        }
        m_Dev.Poll();
        m_Game.SetShowColliders(m_Dev.GetToggles().colliders3D);
        Samples::FrameReport report;
        if (const auto *stats = m_Game.GetRenderStatistics()) {
            report.has3D = true;
            report.drawCalls3D = stats->drawCalls;
            report.shadowDrawCalls3D = stats->shadowDrawCalls;
            report.triangles3D = stats->triangles;
            report.visible3D = stats->visible;
            report.culled3D = stats->culled;
            report.cpuRender3DMilliseconds = stats->cpuMilliseconds;
            report.gpu3DMilliseconds = stats->gpuMilliseconds;
            report.gpu3DAvailable = stats->gpuTimeAvailable;
        }
        if (Engine::Render::RenderDevice *device = m_Game.GetDevice()) {
            const std::uint64_t drawCalls = device->GetDrawCallCount();
            report.drawCalls2D = drawCalls - m_LastDrawCalls;
            m_LastDrawCalls = drawCalls;
        }
        const Lantern::ResourceReport resources = m_Game.GetResources();
        report.liveAssets = resources.liveAssets;
        report.liveVoices = resources.liveVoices;
        report.entities = resources.liveEntities;
        report.bodies3D = resources.liveBodies;
        const auto save = [this](std::string &error) { return m_Game.SaveLevelDefinition(error); };
        m_Dev.Show(report, m_Game.GetLevelDefinition(), save);
    }

    static Lantern::GameOptions MakeGameOptions(const Options &options,
                                                const Engine::ActionRecording *replay) {
        Lantern::GameOptions game;
        game.assetRoot = options.assetRoot;
        game.saveDirectory = options.saveDirectory;
        game.nullAudio = options.nullAudio;
        game.replay = replay;
        game.record = !options.record.empty();
        game.loopReplay = options.loop && replay != nullptr;
        if (options.exitOnVictory || game.loopReplay) {
            game.exitAfterVictoryTicks = 60;
        }
        return game;
    }

    void CaptureFrame() {
#if !defined(_WIN32)
        if (m_Options.video.empty()) {
            return;
        }
        if (m_Video == nullptr && !m_VideoFailed && m_Frames >= 3) {
            m_VideoWidth = GetFramebufferWidth();
            m_VideoHeight = GetFramebufferHeight();
            const std::string command =
                "ffmpeg -y -loglevel error -f rawvideo -pix_fmt rgba -s " +
                std::to_string(m_VideoWidth) + "x" + std::to_string(m_VideoHeight) +
                " -r 60 -i - -vf vflip -c:v libx264 -pix_fmt yuv420p -crf 20 \"" + m_Options.video +
                "\"";
            m_Video = popen(command.c_str(), "w");
            m_VideoFailed = m_Video == nullptr;
            if (m_VideoFailed) {
                Engine::Log::Error("[lantern] could not start ffmpeg for --video");
            }
        }
        if (m_Video == nullptr || GetFramebufferWidth() != m_VideoWidth ||
            GetFramebufferHeight() != m_VideoHeight) {
            ++m_VideoSkipped;
            return;
        }
        if (m_Game.ReadFramebuffer(static_cast<int>(m_VideoWidth), static_cast<int>(m_VideoHeight),
                                   m_Pixels)) {
            std::fwrite(m_Pixels.data(), 1, m_Pixels.size(), m_Video);
        }
#endif
    }

    void CaptureScreenshot() {
        if (m_Options.screenshotDir.empty() || m_Options.screenshotEvery <= 0 ||
            m_Frames % m_Options.screenshotEvery != 0) {
            return;
        }
        const int width = static_cast<int>(GetFramebufferWidth());
        const int height = static_cast<int>(GetFramebufferHeight());
        if (!m_Game.ReadFramebuffer(width, height, m_Pixels)) {
            return;
        }
        std::filesystem::create_directories(m_Options.screenshotDir);
        char name[64];
        std::snprintf(name, sizeof(name), "frame-%06lld.ppm", m_Frames);
        std::ofstream out(m_Options.screenshotDir / name, std::ios::binary);
        out << "P6\n" << width << ' ' << height << "\n255\n";
        for (int y = height - 1; y >= 0; --y) {
            for (int x = 0; x < width; ++x) {
                const std::size_t index =
                    (static_cast<std::size_t>(y) * static_cast<std::size_t>(width) +
                     static_cast<std::size_t>(x)) *
                    4u;
                out.write(reinterpret_cast<const char *>(m_Pixels.data() + index), 3);
            }
        }
    }

    void WritePerformance() const {
        if (m_Options.perfCsv.empty() || m_Samples.empty()) {
            return;
        }
        std::ofstream out(m_Options.perfCsv);
        out << "frame,cpu_ms,interval_ms,gpu_ms,draw_calls,triangles\n";
        for (std::size_t i = 0; i < m_Samples.size(); ++i) {
            const Sample &s = m_Samples[i];
            out << i << ',' << s.cpu << ',' << s.interval << ',' << s.gpu << ',' << s.draws << ','
                << s.triangles << '\n';
        }
        const auto percentile = [](std::vector<double> values, double p) {
            if (values.empty()) {
                return 0.0;
            }
            std::sort(values.begin(), values.end());
            const std::size_t index =
                std::min(values.size() - 1,
                         static_cast<std::size_t>(p * static_cast<double>(values.size())));
            return values[index];
        };
        std::vector<double> cpu, intervals, gpu;
        std::uint64_t maxDraws = 0;
        for (std::size_t i = 0; i < m_Samples.size(); ++i) {
            cpu.push_back(m_Samples[i].cpu);
            if (i > 0) {
                intervals.push_back(m_Samples[i].interval); // first spans initialization
            }
            if (m_Samples[i].gpu >= 0.0) {
                gpu.push_back(m_Samples[i].gpu);
            }
            maxDraws = std::max(maxDraws, m_Samples[i].draws);
        }
        std::cout << "perf frames=" << m_Samples.size() << " cpu_p50_ms=" << percentile(cpu, 0.5)
                  << " cpu_p99_ms=" << percentile(cpu, 0.99)
                  << " interval_p50_ms=" << percentile(intervals, 0.5)
                  << " interval_p99_ms=" << percentile(intervals, 0.99)
                  << " interval_max_ms=" << percentile(intervals, 1.0)
                  << " gpu_p50_ms=" << percentile(gpu, 0.5)
                  << " gpu_p99_ms=" << percentile(gpu, 0.99) << " draw_calls_max=" << maxDraws
                  << '\n';
    }

    Options m_Options;
    Lantern::Game m_Game;
    Samples::DevToolsHost m_Dev; // after m_Game: destroyed first (uses its device)
    std::uint64_t m_LastDrawCalls = 0;
    Lantern::ResourceReport m_Final;
    Clock::time_point m_Start, m_LastFrame, m_FrameStart;
    long long m_Frames = 0;
    std::vector<Sample> m_Samples;
    Lantern::Performance::Capture m_Performance;
    std::vector<unsigned char> m_Pixels;
#if !defined(_WIN32)
    FILE *m_Video = nullptr;
    bool m_VideoFailed = false;
    long long m_VideoSkipped = 0;
    std::size_t m_VideoWidth = 0, m_VideoHeight = 0;
#endif
};

} // namespace

int main(int argc, char **argv) {
    try {
        const Options options = Parse(argc, argv);
#if !defined(_WIN32) && !defined(__APPLE__)
        if (options.skipWithoutDisplay) {
            const char *display = std::getenv("DISPLAY");
            const char *wayland = std::getenv("WAYLAND_DISPLAY");
            if ((display == nullptr || display[0] == '\0') &&
                (wayland == nullptr || wayland[0] == '\0')) {
                std::cout << "SKIP: no display\n";
                return 77;
            }
        }
#endif
        Engine::ActionRecording replay;
        const Engine::ActionRecording *replayPointer = nullptr;
        std::filesystem::path replayPath = options.replay;
        if (options.demo) {
            const auto root = options.assetRoot.empty()
                                  ? Engine::Assets::AssetManager::ResolveRoot()
                                  : options.assetRoot;
            replayPath = root / "scene3d" / "demo.rec";
        }
        if (!replayPath.empty()) {
            std::string text;
            std::string error;
            if (!Engine::Gameplay::ReadFile(replayPath, text, error) ||
                !replay.Deserialize(text, error)) {
                throw std::runtime_error("could not load replay " + replayPath.u8string() + ": " +
                                         error);
            }
            replayPointer = &replay;
        }

        Options effective = options;
        if (replayPointer != nullptr && effective.saveDirectory.empty()) {
            // Replays start from a fresh save so the title menu matches the recording.
            effective.saveDirectory =
                std::filesystem::temp_directory_path() /
                ("lantern-yard-replay-" + std::to_string(Clock::now().time_since_epoch().count()));
        }

        bool victory = false;
        std::uint64_t hash = 0;
        Lantern::ResourceReport resources;
        std::string perfReport;
        {
            LanternApp app(effective, replayPointer);
            app.Run();
            const Lantern::GameStats &stats = app.GetGame().GetStats();
            victory = stats.victory || stats.restarts > 0;
            hash = app.GetGame().GetHash();
            resources = app.GetFinalResources();
            if (!options.perfReport.empty()) {
                perfReport = app.GetPerformanceReport();
            }
            std::cout << "frames=" << app.GetFrames() << " ticks=" << app.GetGame().GetTick()
                      << " lanterns=" << stats.lanternsLit << " gate=" << (stats.gateOpened ? 1 : 0)
                      << " jumps=" << stats.jumps << " respawns=" << stats.respawns
                      << " restarts=" << stats.restarts << " victory=" << (victory ? 1 : 0)
                      << " hash=" << Lantern::HashToHex(hash) << '\n';
        }
        if (replayPointer != nullptr && options.saveDirectory.empty()) {
            std::error_code ignored;
            std::filesystem::remove_all(effective.saveDirectory, ignored);
        }

        int status = 0;
        if (options.exitOnVictory && replayPointer != nullptr) {
            const std::string expected = replay.GetMetadata("hash");
            if (!victory) {
                std::cerr << "FAIL: replay ended without victory\n";
                status = 1;
            } else if (!options.loop && options.exactHash && !expected.empty() &&
                       expected != Lantern::HashToHex(hash)) {
                std::cerr << "FAIL: replay hash " << Lantern::HashToHex(hash) << " != recorded "
                          << expected << '\n';
                status = 1;
            }
        }
        if (options.checkResources) {
            const std::size_t backings = Engine::Memory::GetLiveBackingCount();
            std::cout << "resources assets=" << resources.liveAssets
                      << " voices=" << resources.liveVoices
                      << " gpu=" << resources.liveRenderResources << " memory_backings=" << backings
                      << '\n';
            if (resources.liveAssets != 0 || resources.liveVoices != 0 ||
                resources.liveRenderResources != 0 || backings != 0) {
                std::cerr << "FAIL: resources leaked at exit\n";
                status = 1;
            }
        }
        if (status == 0 && !options.perfReport.empty()) {
            if (options.perfReport.has_parent_path()) {
                std::filesystem::create_directories(options.perfReport.parent_path());
            }
            std::string error;
            if (!Engine::Gameplay::WriteFileAtomic(options.perfReport, perfReport, error)) {
                throw std::runtime_error("could not write --perf-report: " + error);
            }
            std::cout << "perf_report " << options.perfReport.u8string() << '\n';
        }
        return status;
    } catch (const std::exception &exception) {
        std::cerr << "fatal: " << exception.what() << '\n';
        return 1;
    }
}
