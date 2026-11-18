#pragma once
// P25 OpenWorld sandbox core, shared by the game binary and the headless
// traversal/soak tests. One fixed 60 Hz tick per Step(). Streams the cooked
// world around the player (terrain/building physics, navigation tiles and,
// with graphics, GPU models), simulates the on-foot character and a drivable
// Jolt vehicle, lane traffic with physics proxies near the player, behaviour-
// tree pedestrians on the navigation mesh, time of day and weather.
#include "Engine/AI/Traffic.hpp"
#include "Engine/Navigation/Crowd.hpp"
#include "Engine/Navigation/TileStreamer.hpp"
#include "Engine/Physics3D/World.hpp"
#include "Engine/Render3D/Atmosphere.hpp"
#include "WorldLayout.hpp"
#include <memory>
#include <string>
namespace OpenWorld {
struct SandboxOptions {
    std::filesystem::path archive;
    int widthCells = 128, depthCells = 128; // the layout the archive was cooked from
    bool graphics = false;                  // create GL models (requires a current context)
    // Block on streaming/navigation and lift the wall-clock streaming budget so
    // residency, unloads and rebases depend only on the player's position.
    bool deterministic = false;
    int pedestrians = 60, cars = 36;
    float startHour = 17.5f, dayMinutes = 24; // real minutes per 24-hour game day
    std::uint32_t seed = 1;
    float loadRadius = 150, unloadRadius = 210;
    const Engine::Render3D::ModelData *walker = nullptr; // rig/clips (and mesh for graphics)
};
struct SandboxInput {
    float moveX = 0, moveY = 0; // on foot, camera relative (+Y forward)
    bool run = false, jump = false, interact = false;
    float throttle = 0, steer = 0, brake = 0, handBrake = 0;
    float cameraTurn = 0; // radians per second
};
enum class PlayerMode { OnFoot, Driving };
struct SandboxTelemetry {
    Engine::World::StreamingTelemetry streaming;
    Engine::Navigation::TileStreamTelemetry navigation;
    Engine::Navigation::CrowdStatistics crowd;
    Engine::AI::TrafficStatistics traffic;
    std::size_t bodies = 0, vehicles = 0, characters = 0, navTiles = 0, pedestrians = 0,
                trafficProxies = 0;
    // Budget accounting (AUD-02): streamMilliseconds is this tick's total
    // main-thread streaming work (world updates, navigation publication and
    // retries; worker waits excluded); streamBytes is streamed cells (resident
    // + reserved) + resident navigation tiles + retained navigation inputs + a
    // 64 KiB output reservation per in-flight navigation build.
    double streamMilliseconds = 0, peakStreamMilliseconds = 0, stepMilliseconds = 0,
           peakStepMilliseconds = 0;
    // Breakdown of streamMilliseconds (world includes upload/rebase callbacks).
    double streamWorldMilliseconds = 0, streamNavigationMilliseconds = 0,
           streamRebaseMilliseconds = 0, streamUploadMilliseconds = 0, streamUnloadMilliseconds = 0,
           streamCpuMilliseconds = 0;
    std::uint64_t streamUnloads = 0; // cells destroyed this tick
    std::string lastUpload;          // diagnostic: segment timings of the latest cell upload
    // Diagnostic: main-thread context switches and page faults during this tick's streaming.
    long streamVoluntarySwitches = 0, streamInvoluntarySwitches = 0, streamMinorFaults = 0,
         streamMajorFaults = 0;
    std::size_t streamBytes = 0, peakBytes = 0, navTileBytes = 0, navRetries = 0;
    std::uint64_t ticks = 0, laps = 0, enters = 0, exits = 0, recoveries = 0;
    double walked = 0, driven = 0;
    PlayerMode mode = PlayerMode::OnFoot;
    Engine::World::Position player;
    float speed = 0, hours = 0;
    Engine::Render3D::Weather weather;
    float wetness = 0;
    int autopilotPhase = 0;
    std::size_t autopilotWaypoint = 0;
    std::int64_t unaccountedBodies = 0; // must stay 0: no orphaned physics bodies
};
class SandboxGame {
  public:
    explicit SandboxGame(SandboxOptions options);
    ~SandboxGame();
    SandboxGame(const SandboxGame &) = delete;
    SandboxGame &operator=(const SandboxGame &) = delete;
    void SetAutopilot(bool enabled);
    void Step(const SandboxInput &input);
    // Graphics: instances, lights, camera and atmosphere for the latest tick.
    struct Frame {
        std::vector<Engine::Render3D::Instance> instances;
        Engine::Render3D::Lighting lighting;
        Engine::Render3D::RenderSettings settings;
        Engine::Render3D::Camera3D camera;
        Engine::Render3D::SkyState sky;
        Vec3 listener, listenerForward{0, 0, -1}, engineSource;
        float engineLoad = 0;
    };
    void BuildFrame(Frame &frame, float alpha, float aspect);
    const SandboxTelemetry &GetTelemetry() const noexcept;
    const Layout &GetLayout() const noexcept;
    std::uint64_t Hash() const;
    // Releases streamed cells, agents, traffic proxies, player and vehicle;
    // returns false when any physics body, navigation tile or agent survives.
    bool Shutdown();

  private:
    struct Impl;
    std::unique_ptr<Impl> m_Impl;
};
} // namespace OpenWorld
