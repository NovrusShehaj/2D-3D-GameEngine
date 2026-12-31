// main.cpp
// P13: Lumen Leap executable. Interactive by default; replay, demo, soak,
// performance-capture, and resource-check modes support Release Gate A.
#include "PlatformerGame.hpp"

#include "DevToolsHost.hpp"

#include "Engine/Assets/AssetManager.hpp"
#include "Engine/Core/Application.hpp"
#include "Engine/Core/Log.hpp"
#include "Engine/Gameplay/SaveGame.hpp"
#include "Engine/Memory/Memory.hpp"
#include "Engine/Render/RenderDevice.hpp"
#include "Engine/Scene/SceneSerializer.hpp"

#include <algorithm>
#include <chrono>
#include <cstdint>
#include <cstdio>
#include <cstdlib>
#include <ctime>
#include <filesystem>
#include <fstream>
#include <iostream>
#include <sstream>
#include <stdexcept>
#include <string>
#include <string_view>
#include <vector>

#if defined(__unix__) || defined(__APPLE__)
#include <sys/utsname.h>
#endif

namespace {

using Clock = std::chrono::steady_clock;

struct Options {
    bool nullAudio = false;
    std::string replay;
    bool demo = false;
    bool loop = false;
    std::string record;
    long long frames = 0;
    double seconds = 0.0;
    // Paths stay paths: values built here (the replay save directory) must not be
    // narrowed to the Windows ANSI code page.
    std::filesystem::path saveDirectory;
    std::filesystem::path assetRoot;
    double fps = 0.0;
    bool uncapped = false;
    std::string perfCsv;
    std::string perfReport;
    std::string video;
    bool exitOnVictory = false;
    bool checkResources = false;
    std::size_t width = 1280;
    std::size_t height = 720;
    bool fullscreen = false;
    bool skipWithoutDisplay = false;
    bool devui = false;
    std::string screenshotDir;
    long long screenshotEvery = 0;
};

const char *const kUsage =
    "Usage: Platformer2D [options]\n"
    "  --null-audio            use the null mixer (no audio device)\n"
    "  --replay FILE           drive the game from an action recording\n"
    "  --demo                  replay the bundled demo (assets/platformer/demo.rec)\n"
    "  --loop                  with a replay: restart from the title after victory\n"
    "  --record FILE           write every consumed action frame on exit\n"
    "  --exit-on-victory       quit 60 ticks after the victory screen appears\n"
    "  --frames N | --seconds S  stop after N rendered frames / S wall seconds\n"
    "  --fps N | --uncapped    disable vsync; limit to N fps or run uncapped\n"
    "  --perf-csv FILE         write per-frame CPU and interval times\n"
    "  --perf-report FILE      write one JSON record: interval p99, machine, resolution, vsync\n"
    "  --video FILE.mp4        pipe rendered frames to ffmpeg (POSIX)\n"
    "  --check-resources       nonzero exit if GPU/assets/voices/memory leak\n"
    "  --save-dir DIR          save/bindings directory (default: per-user data)\n"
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
                Engine::Log::Warning(
                    "[platformer] --devui ignored: built without ENGINE_BUILD_DEVUI");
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
    config.title = "Lumen Leap - GameEngine 2D slice";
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

class PlatformerApp final : public Engine::Application {
  public:
    PlatformerApp(const Options &options, const Engine::ActionRecording *replay)
        : Application(MakeConfig(options)), m_Options(options),
          m_Game(MakeGameOptions(options, replay)) {}

    void Initialize() override {
        if (!m_Options.demo && m_Options.replay.empty()) {
            m_Dev.CaptureLog(); // keep startup messages for the DevUI console
        }
        m_Game.Initialize(GetWindow());
        // P19: developer tools exist only in ENGINE_BUILD_DEVUI builds and
        // never during replays, so recorded runs stay byte-identical.
        if (!m_Options.demo && m_Options.replay.empty()) {
            m_Dev.Initialize(GetWindow(), m_Game.GetDevice(), m_Game.GetAssets(), m_Options.devui);
        }
        // A10: capture what the machine and the window actually did. The
        // renderer string needs a live context, and the framebuffer size can
        // differ from --size under a HiDPI scale or a tiling window manager, so
        // it is sampled after the first swap rather than from the request.
        if (const Engine::Render::RenderDevice *device = m_Game.GetDevice()) {
            m_RendererInfo = device->GetRendererInfo();
        }
        // m_Config is the configuration the Application actually applied, so
        // the report states the effective vsync and frame-limiter state.
        m_Vsync = m_Config.vsync;
        m_FrameLimitRate = m_Config.frameLimiter ? m_Config.frameLimitRate : 0.0;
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
        const auto end = Clock::now();
        ++m_Frames;
        if (!m_Options.perfCsv.empty() || !m_Options.perfReport.empty()) {
            m_CpuMs.push_back(
                std::chrono::duration<double, std::milli>(end - m_FrameStart).count());
            m_IntervalMs.push_back(
                std::chrono::duration<double, std::milli>(m_FrameStart - m_LastFrame).count());
        }
        m_LastFrame = m_FrameStart;
        // Track the framebuffer every frame: a tiling window manager or a HiDPI
        // compositor can resize after the first frames, so a single early sample
        // would miss exactly the case this field exists for.
        const std::size_t framebufferWidth = GetFramebufferWidth();
        const std::size_t framebufferHeight = GetFramebufferHeight();
        m_FramebufferWidth = framebufferWidth;
        m_FramebufferHeight = framebufferHeight;
        if (m_FirstFramebufferWidth == 0) {
            m_FirstFramebufferWidth = framebufferWidth;
            m_FirstFramebufferHeight = framebufferHeight;
            m_MinFramebufferWidth = framebufferWidth;
            m_MinFramebufferHeight = framebufferHeight;
            m_MaxFramebufferWidth = framebufferWidth;
            m_MaxFramebufferHeight = framebufferHeight;
        } else {
            m_MinFramebufferWidth = std::min(m_MinFramebufferWidth, framebufferWidth);
            m_MinFramebufferHeight = std::min(m_MinFramebufferHeight, framebufferHeight);
            m_MaxFramebufferWidth = std::max(m_MaxFramebufferWidth, framebufferWidth);
            m_MaxFramebufferHeight = std::max(m_MaxFramebufferHeight, framebufferHeight);
        }
        m_Dev.EndFrame(static_cast<int>(framebufferWidth), static_cast<int>(framebufferHeight));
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
        m_Victory = m_Game.GetStats().victory;
        m_Hash = m_Game.GetHash();
        m_Dev.Shutdown();
        m_Final = m_Game.Shutdown();
        if (!m_Options.record.empty()) {
            Engine::ActionRecording recording = m_Game.GetRecording();
            recording.SetMetadata("hash", Platformer::HashToHex(m_Game.GetHash()));
            recording.SetMetadata("ticks", std::to_string(m_Game.GetTick()));
            std::string error;
            if (!Engine::Gameplay::WriteFileAtomic(m_Options.record, recording.Serialize(),
                                                   error)) {
                Engine::Log::Error("[platformer] could not write recording: ", error);
            }
        }
        WritePerformance();
        WritePerfReport();
    }

    const Platformer::Game &GetGame() const { return m_Game; }
    const Platformer::ResourceReport &GetFinalResources() const { return m_Final; }
    long long GetFrames() const { return m_Frames; }

  private:
    void UpdateDevTools() {
        if (!m_Dev.IsActive()) {
            return;
        }
        for (const auto &texture : m_Game.GetTextures()) {
            m_Dev.Watch(texture); // sprite sheet and current tileset
        }
        m_Dev.Poll();
        m_Game.SetShowColliders(m_Dev.GetToggles().colliders2D);
        Engine::Render::RenderDevice *device = m_Game.GetDevice();
        Samples::FrameReport report;
        const std::uint64_t drawCalls = device != nullptr ? device->GetDrawCallCount() : 0;
        report.drawCalls2D = drawCalls - m_LastDrawCalls;
        m_LastDrawCalls = drawCalls;
        const Platformer::ResourceReport resources = m_Game.GetResources();
        report.liveAssets = resources.liveAssets;
        report.liveVoices = resources.liveVoices;
        report.entities = resources.liveEntities;
        report.bodies2D = resources.liveBodies;
        Engine::Scene::Scene *scene = m_Game.GetScene();
        const auto save = [this, scene](std::string &error) {
            std::string json;
            if (scene == nullptr || !Engine::Scene::SceneSerializer::Save(*scene, json, error)) {
                return false;
            }
            // Levels are authored in Tiled; the inspector saves a snapshot.
            const auto path = m_Game.GetSavePath().parent_path() / "devui-scene.json";
            return Engine::Gameplay::WriteFileAtomic(path, json, error);
        };
        m_Dev.Show(report, scene, save);
    }

    static Platformer::GameOptions MakeGameOptions(const Options &options,
                                                   const Engine::ActionRecording *replay) {
        Platformer::GameOptions game;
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
        // Open the encoder once the window has settled (startup resizes happen
        // in the first frames on some window systems), then keep that size.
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
                Engine::Log::Error("[platformer] could not start ffmpeg for --video");
            }
        }
        if (m_Video == nullptr || GetFramebufferWidth() != m_VideoWidth ||
            GetFramebufferHeight() != m_VideoHeight) {
            ++m_VideoSkipped;
            return;
        }
        // Rendering goes straight to the default framebuffer; read it back.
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
        std::snprintf(name, sizeof(name), "/frame-%06lld.ppm", m_Frames);
        std::ofstream out(m_Options.screenshotDir + name, std::ios::binary);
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
        if (m_Options.perfCsv.empty() || m_CpuMs.empty()) {
            return;
        }
        std::ofstream out(m_Options.perfCsv);
        out << "frame,cpu_ms,interval_ms\n";
        for (std::size_t i = 0; i < m_CpuMs.size(); ++i) {
            out << i << ',' << m_CpuMs[i] << ',' << m_IntervalMs[i] << '\n';
        }
        // Skip the first frame's interval (it spans initialization).
        std::vector<double> intervals(m_IntervalMs.begin() + 1, m_IntervalMs.end());
        if (intervals.empty()) {
            intervals.push_back(0.0);
        }
        std::cout << "perf frames=" << m_CpuMs.size() << " cpu_p50_ms=" << Percentile(m_CpuMs, 0.5)
                  << " cpu_p99_ms=" << Percentile(m_CpuMs, 0.99)
                  << " interval_p50_ms=" << Percentile(intervals, 0.5)
                  << " interval_p99_ms=" << Percentile(intervals, 0.99)
                  << " interval_max_ms=" << Percentile(intervals, 1.0) << '\n';
    }

    // Gate A A10: one machine-readable record so a reference-machine run can be
    // compared with another without re-deriving percentiles from the CSV. The
    // percentiles are recomputed from m_IntervalMs here, independently of
    // --perf-csv, so the report stands on its own.
    void WritePerfReport() const {
        if (m_Options.perfReport.empty() || m_IntervalMs.size() < 2) {
            return;
        }
        std::vector<double> intervals(m_IntervalMs.begin() + 1, m_IntervalMs.end());
        std::vector<double> cpu(m_CpuMs.begin() + 1, m_CpuMs.end());
        if (cpu.empty()) {
            cpu.push_back(0.0);
        }
        // A p99 above 16.6 ms means the 60 Hz budget was missed at that percentile.
        constexpr double kBudgetMs = 16.6;
        const double p99 = Percentile(intervals, 0.99);
        // A10 is specified at 1920x1080. A run that got a different framebuffer
        // (a tiling window manager, a HiDPI scale, a compositor that shrank the
        // window) is not a measurement at the requested resolution, so the
        // report says so instead of leaving the reader to compare fields.
        const bool sizeMatches =
            m_FramebufferWidth == m_Options.width && m_FramebufferHeight == m_Options.height;
        std::ostringstream json;
        json << "{\n";
        json << "  \"schema\": \"gameengine.frame_time_report.v2\",\n";
        json << "  \"sample\": \"Platformer2D\",\n";
        json << "  \"gate_item\": \"A10\",\n";
        json << "  \"generated_utc\": \"" << UtcTimestamp() << "\",\n";
        // frames is the interval sample count the percentiles are drawn from;
        // rendered_frames includes the first frame, whose interval spans
        // initialization and is therefore excluded from the percentiles.
        json << "  \"frames\": " << intervals.size() << ",\n";
        json << "  \"rendered_frames\": " << m_IntervalMs.size() << ",\n";
        json << "  \"frame_interval_ms\": {\"p50\": " << Percentile(intervals, 0.50)
             << ", \"p95\": " << Percentile(intervals, 0.95) << ", \"p99\": " << p99
             << ", \"max\": " << Percentile(intervals, 1.0) << "},\n";
        json << "  \"frame_cpu_ms\": {\"p50\": " << Percentile(cpu, 0.50)
             << ", \"p99\": " << Percentile(cpu, 0.99) << "},\n";
        json << "  \"budget_ms\": " << kBudgetMs << ",\n";
        json << "  \"budget_met_at_p99\": " << (p99 <= kBudgetMs ? "true" : "false") << ",\n";
        json << "  \"vsync\": " << (m_Vsync ? "true" : "false") << ",\n";
        json << "  \"frame_limiter_fps\": " << m_FrameLimitRate << ",\n";
        json << "  \"requested_size\": {\"width\": " << m_Options.width
             << ", \"height\": " << m_Options.height << "},\n";
        json << "  \"framebuffer_size\": {\"width\": " << m_FramebufferWidth
             << ", \"height\": " << m_FramebufferHeight << "},\n";
        json << "  \"framebuffer_size_first\": {\"width\": " << m_FirstFramebufferWidth
             << ", \"height\": " << m_FirstFramebufferHeight << "},\n";
        json << "  \"framebuffer_size_min\": {\"width\": " << m_MinFramebufferWidth
             << ", \"height\": " << m_MinFramebufferHeight << "},\n";
        json << "  \"framebuffer_size_max\": {\"width\": " << m_MaxFramebufferWidth
             << ", \"height\": " << m_MaxFramebufferHeight << "},\n";
        json << "  \"resolution_matches_request\": " << (sizeMatches ? "true" : "false") << ",\n";
        json << "  \"resized_during_run\": "
             << (m_FirstFramebufferWidth != m_FramebufferWidth ||
                         m_FirstFramebufferHeight != m_FramebufferHeight ||
                         m_MinFramebufferWidth != m_MaxFramebufferWidth ||
                         m_MinFramebufferHeight != m_MaxFramebufferHeight
                     ? "true"
                     : "false")
             << ",\n";
        json << "  \"renderer\": \"" << Escape(m_RendererInfo) << "\",\n";
        json << "  \"machine\": {\"os\": \"" << Escape(MachineOs()) << "\", \"kernel\": \""
             << Escape(MachineKernel()) << "\", \"arch\": \"" << Escape(MachineArch())
             << "\", \"cpu\": \"" << Escape(MachineCpu()) << "\"},\n";
        json << "  \"outcome\": {\"victory\": " << (m_Victory ? "true" : "false")
             << ", \"hash\": \"" << Platformer::HashToHex(m_Hash) << "\"},\n";
        json << "  \"note\": \"Local capture only. Gate A A10 requires a run on the "
                "owner-named reference machine at 1920x1080 with vsync off.\"\n";
        json << "}\n";

        std::error_code ignored;
        const std::filesystem::path path = m_Options.perfReport;
        if (path.has_parent_path()) {
            std::filesystem::create_directories(path.parent_path(), ignored);
        }
        std::string error;
        if (!Engine::Gameplay::WriteFileAtomic(path, json.str(), error)) {
            Engine::Log::Error("[platformer] could not write --perf-report: ", error);
            return;
        }
        std::cout << "perf_report " << path.u8string() << '\n';
    }

    // Nearest-rank percentile, shared by the CSV line and the JSON report so the
    // two definitions cannot drift.
    static double Percentile(std::vector<double> values, double p) {
        if (values.empty()) {
            return 0.0;
        }
        std::sort(values.begin(), values.end());
        const std::size_t index = std::min(
            values.size() - 1, static_cast<std::size_t>(p * static_cast<double>(values.size())));
        return values[index];
    }

    static std::string Escape(std::string_view text) {
        std::string escaped;
        escaped.reserve(text.size());
        for (const char character : text) {
            switch (character) {
            case '"':
                escaped += "\\\"";
                break;
            case '\\':
                escaped += "\\\\";
                break;
            case '\n':
                escaped += "\\n";
                break;
            case '\r':
                escaped += "\\r";
                break;
            case '\t':
                escaped += "\\t";
                break;
            default:
                if (static_cast<unsigned char>(character) < 0x20) {
                    char buffer[8];
                    std::snprintf(buffer, sizeof(buffer), "\\u%04x",
                                  static_cast<unsigned int>(static_cast<unsigned char>(character)));
                    escaped += buffer;
                } else {
                    escaped += character;
                }
            }
        }
        return escaped;
    }

    static std::string UtcTimestamp() {
        const std::time_t now = std::time(nullptr);
        std::tm utc{};
#if defined(_WIN32)
        gmtime_s(&utc, &now);
#else
        gmtime_r(&now, &utc);
#endif
        char buffer[32];
        std::strftime(buffer, sizeof(buffer), "%Y-%m-%dT%H:%M:%SZ", &utc);
        return buffer;
    }

    static std::string MachineOs() {
#if defined(_WIN32)
        return "Windows";
#elif defined(__APPLE__)
        return "macOS";
#elif defined(__linux__)
        return "Linux";
#else
        return "unknown";
#endif
    }

    static std::string MachineArch() {
#if defined(__x86_64__) || defined(_M_X64)
        return "x86_64";
#elif defined(__aarch64__) || defined(_M_ARM64)
        return "arm64";
#elif defined(__i386__) || defined(_M_IX86)
        return "x86";
#else
        return "unknown";
#endif
    }

    static std::string MachineKernel() {
#if defined(__unix__) || defined(__APPLE__)
        struct utsname info {};
        if (uname(&info) == 0) {
            return std::string(info.sysname) + " " + info.release;
        }
#endif
        return "unknown";
    }

    // The CPU model is the one field that most changes between reference
    // machines, so it is read from the OS rather than guessed.
    static std::string MachineCpu() {
#if defined(__linux__)
        std::ifstream cpuinfo("/proc/cpuinfo");
        std::string line;
        while (std::getline(cpuinfo, line)) {
            constexpr std::string_view key = "model name";
            if (line.compare(0, key.size(), key) == 0) {
                const auto colon = line.find(':');
                if (colon != std::string::npos) {
                    std::string model = line.substr(colon + 1);
                    const auto first = model.find_first_not_of(" \t");
                    const auto last = model.find_last_not_of(" \t");
                    return first == std::string::npos ? "unknown"
                                                      : model.substr(first, last - first + 1);
                }
            }
        }
        return "unknown";
#else
        return "unknown";
#endif
    }

    Options m_Options;
    Platformer::Game m_Game;
    Samples::DevToolsHost m_Dev; // after m_Game: destroyed first (uses its device)
    std::uint64_t m_LastDrawCalls = 0;
    Platformer::ResourceReport m_Final;
    Clock::time_point m_Start, m_LastFrame, m_FrameStart;
    long long m_Frames = 0;
    std::vector<double> m_CpuMs, m_IntervalMs;
    std::vector<unsigned char> m_Pixels;
    // Captured while the context is live: GetRendererInfo() needs a current
    // context, and Shutdown() runs after the game released its device.
    std::string m_RendererInfo = "unavailable";
    // The framebuffer size can differ from --size under a HiDPI scale or a
    // tiling window manager, and it can change mid-run, so the report records
    // the first, last, min and max sizes it observed rather than one sample.
    std::size_t m_FramebufferWidth = 0;
    std::size_t m_FramebufferHeight = 0;
    std::size_t m_FirstFramebufferWidth = 0;
    std::size_t m_FirstFramebufferHeight = 0;
    std::size_t m_MinFramebufferWidth = 0;
    std::size_t m_MinFramebufferHeight = 0;
    std::size_t m_MaxFramebufferWidth = 0;
    std::size_t m_MaxFramebufferHeight = 0;
    bool m_Vsync = true;
    double m_FrameLimitRate = 0.0;
    bool m_Victory = false;
    std::uint64_t m_Hash = 0;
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
            replayPath = root / "platformer" / "demo.rec";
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
            const auto directory =
                std::filesystem::temp_directory_path() /
                ("lumen-leap-replay-" + std::to_string(Clock::now().time_since_epoch().count()));
            effective.saveDirectory = directory;
        }

        bool victory = false;
        std::uint64_t hash = 0;
        Platformer::ResourceReport resources;
        long long frames = 0;
        int restarts = 0;
        {
            PlatformerApp app(effective, replayPointer);
            app.Run();
            victory = app.GetGame().GetStats().victory || app.GetGame().GetStats().restarts > 0;
            hash = app.GetGame().GetHash();
            restarts = app.GetGame().GetStats().restarts;
            resources = app.GetFinalResources();
            frames = app.GetFrames();
            std::cout << "frames=" << frames << " ticks=" << app.GetGame().GetTick()
                      << " coins=" << app.GetGame().GetStats().coins
                      << " deaths=" << app.GetGame().GetStats().deaths
                      << " levels=" << app.GetGame().GetStats().levelsCompleted
                      << " restarts=" << restarts << " victory=" << (victory ? 1 : 0)
                      << " hash=" << Platformer::HashToHex(hash) << '\n';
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
            } else if (!options.loop && !expected.empty() &&
                       expected != Platformer::HashToHex(hash)) {
                std::cerr << "FAIL: replay hash " << Platformer::HashToHex(hash) << " != recorded "
                          << expected << '\n';
                status = 1;
            }
        }
        if (options.checkResources) {
            const std::size_t backings = Engine::Memory::GetLiveBackingCount();
            // ENG-P1-007: after the application (and so its window) is gone, no GL
            // object may remain and none may have been released without a context.
            const auto gpuAfterExit = Engine::Render::RenderDevice::GetLiveResourceCount();
            const auto orphaned = Engine::Render::RenderDevice::GetOrphanedReleaseCount();
            std::cout << "resources assets=" << resources.liveAssets
                      << " voices=" << resources.liveVoices
                      << " gpu=" << resources.liveRenderResources << " memory_backings=" << backings
                      << " gpu_after_exit=" << gpuAfterExit << " orphaned_gpu=" << orphaned << '\n';
            if (resources.liveAssets != 0 || resources.liveVoices != 0 ||
                resources.liveRenderResources != 0 || backings != 0 || gpuAfterExit != 0 ||
                orphaned != 0) {
                std::cerr << "FAIL: resources leaked at exit\n";
                status = 1;
            }
        }
        return status;
    } catch (const std::exception &exception) {
        std::cerr << "Platformer2D: " << exception.what() << '\n';
        return 1;
    }
}
