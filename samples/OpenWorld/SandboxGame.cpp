#include "SandboxGame.hpp"
#include "Engine/AI/BehaviorTree.hpp"
#include "Engine/Animation/IK.hpp"
#include "Engine/Assets/PackedArchive.hpp"
#include "Engine/Jobs/JobSystem.hpp"
#include "Engine/Render3D/Renderer3D.hpp"
#include <algorithm>
#include <chrono>
#include <cmath>
#include <cstring>
#include <ctime>
#if defined(__linux__)
#include <sys/resource.h>
#endif
#include <map>
#include <set>
#include <sstream>
#include <stdexcept>
#include <string>
namespace OpenWorld {
using namespace Engine;
namespace {
constexpr float kDt = 1.0f / 60;
constexpr float kPi = 3.14159265f;
constexpr std::uint8_t kLayerTraffic = 1, kLayerPlayer = 2, kLayerVehicle = 3;
Render3D::MeshData UnitBox(Vec3 colour) {
    Render3D::MeshData m;
    const Vec3 p[8] = {{-1, -1, -1}, {1, -1, -1}, {1, 1, -1}, {-1, 1, -1},
                       {-1, -1, 1},  {1, -1, 1},  {1, 1, 1},  {-1, 1, 1}};
    const unsigned faces[6][4] = {{1, 2, 6, 5}, {4, 7, 3, 0}, {3, 7, 6, 2},
                                  {0, 1, 5, 4}, {5, 6, 7, 4}, {0, 3, 2, 1}};
    for (const auto &f : faces) {
        const auto base = std::uint32_t(m.vertices.size());
        const auto n = Normalize(Cross(p[f[1]] - p[f[0]], p[f[2]] - p[f[0]]));
        for (auto i : f) {
            Render3D::Vertex v;
            v.position = p[i];
            v.normal = n;
            v.color[0] = colour.x;
            v.color[1] = colour.y;
            v.color[2] = colour.z;
            m.vertices.push_back(v);
            m.bounds.Include(v.position);
        }
        m.indices.insert(m.indices.end(), {base, base + 1, base + 2, base, base + 2, base + 3});
    }
    return m;
}
Render3D::ModelData Model(Render3D::MeshData mesh, float metallic = 0, float roughness = .7f,
                          Vec3 emissive = {}) {
    Render3D::ModelData d;
    Render3D::Material m;
    m.metallic = metallic;
    m.roughness = roughness;
    m.emissive = emissive;
    d.materials.push_back(m);
    d.meshes.push_back(std::move(mesh));
    return d;
}
Render3D::MeshData UnitRoof(Vec3 colour) {
    Render3D::MeshData m;
    const Vec3 r[6] = {{-1.05f, 0, -1.05f}, {1.05f, 0, -1.05f}, {0, 1, -1.05f},
                       {-1.05f, 0, 1.05f},  {1.05f, 0, 1.05f},  {0, 1, 1.05f}};
    const unsigned tris[8][3] = {{0, 2, 1}, {3, 4, 5}, {0, 3, 5}, {0, 5, 2},
                                 {1, 2, 5}, {1, 5, 4}, {0, 1, 4}, {0, 4, 3}};
    for (const auto &t : tris) {
        const auto base = std::uint32_t(m.vertices.size());
        const auto n = Normalize(Cross(r[t[1]] - r[t[0]], r[t[2]] - r[t[0]]));
        for (auto i : t) {
            Render3D::Vertex v;
            v.position = r[i];
            v.normal = n;
            v.color[0] = colour.x;
            v.color[1] = colour.y;
            v.color[2] = colour.z;
            m.vertices.push_back(v);
            m.bounds.Include(v.position);
        }
        m.indices.insert(m.indices.end(), {base, base + 1, base + 2});
    }
    return m;
}
Physics3D::VehicleDesc CarDesc(Vec3 position, Quaternion rotation) {
    Physics3D::VehicleDesc d;
    d.pose = {position, rotation};
    d.halfExtents = {.9f, .45f, 2.1f};
    Physics3D::VehicleAxle front, rear;
    front.forward = 1.35f;
    front.maxSteerRadians = .55f;
    rear.forward = -1.35f;
    rear.engineTorqueShare = 1;
    rear.maxHandBrakeTorque = 5000;
    d.axles = {front, rear};
    d.layer = kLayerVehicle;
    return d;
}
float Yaw(Vec3 forward) { return std::atan2(forward.x, forward.z); }
Quaternion YawRotation(float yaw) { return AxisAngle({0, 1, 0}, yaw); }
float Hash01(std::uint32_t &s) {
    s ^= s << 13;
    s ^= s >> 17;
    s ^= s << 5;
    return float(s >> 8) / 16777216.0f;
}
struct CellState {
    World::CellKey key;
    Vec3 position;
    Physics3D::World *physics = nullptr;
    Navigation::NavTileStreamer *nav = nullptr;
    std::size_t *owned = nullptr;                      // game-wide count of cell-owned bodies
    std::set<std::pair<int, int>> *navRetry = nullptr; // rejected navigation requests
    double *unloadMilliseconds = nullptr;              // telemetry: destruction time
    std::uint64_t *unloadCount = nullptr;
    std::vector<Physics3D::BodyId> bodies;
    std::vector<World::CellProp> props;
    std::vector<Lamp> lamps;
    std::vector<std::unique_ptr<Render3D::Model>> terrain;
    std::unique_ptr<Render3D::Model> aggregate;
    std::vector<World::LodLevel> lodErrors;
    std::size_t lod = 0;
    World::HierarchicalLod hlod{140, 12, false};
    ~CellState() {
        const auto start = std::chrono::steady_clock::now();
        for (auto b : bodies)
            physics->RemoveBody(b);
        if (owned)
            *owned -= bodies.size();
        if (nav)
            nav->Remove({key.x, key.z});
        if (navRetry)
            navRetry->erase({key.x, key.z});
        terrain.clear();
        aggregate.reset();
        if (unloadMilliseconds) {
            *unloadMilliseconds +=
                std::chrono::duration<double, std::milli>(std::chrono::steady_clock::now() - start)
                    .count();
            ++*unloadCount;
        }
    }
};
// Main-thread CPU time (diagnostic: wall time well above CPU time means the
// thread was preempted or blocked, e.g. in a driver call).
double ThreadCpuMilliseconds() {
#if defined(__linux__)
    timespec t{};
    clock_gettime(CLOCK_THREAD_CPUTIME_ID, &t);
    return double(t.tv_sec) * 1e3 + double(t.tv_nsec) * 1e-6;
#else
    return 0;
#endif
}
// Thread scheduling counters for hitch attribution (Linux; zero elsewhere).
struct ThreadUsage {
    double wall = 0, cpu = 0;
    long voluntary = 0, involuntary = 0, minorFaults = 0, majorFaults = 0;
};
ThreadUsage SampleThread() {
    ThreadUsage u;
    u.wall = std::chrono::duration<double, std::milli>(
                 std::chrono::steady_clock::now().time_since_epoch())
                 .count();
    u.cpu = ThreadCpuMilliseconds();
#if defined(__linux__)
    rusage r{};
    if (getrusage(RUSAGE_THREAD, &r) == 0) {
        u.voluntary = r.ru_nvcsw;
        u.involuntary = r.ru_nivcsw;
        u.minorFaults = r.ru_minflt;
        u.majorFaults = r.ru_majflt;
    }
#endif
    return u;
}
std::string Describe(const char *name, const ThreadUsage &a, const ThreadUsage &b) {
    std::ostringstream o;
    o << name << " wall=" << b.wall - a.wall << " cpu=" << b.cpu - a.cpu
      << " vcsw=" << b.voluntary - a.voluntary << " ivcsw=" << b.involuntary - a.involuntary
      << " minflt=" << b.minorFaults - a.minorFaults << " majflt=" << b.majorFaults - a.majorFaults;
    return o.str();
}
} // namespace
struct SandboxGame::Impl {
    SandboxOptions options;
    Layout layout;
    SandboxTelemetry telemetry;
    std::shared_ptr<const Assets::PackedArchive> archive;
    std::unique_ptr<Jobs::JobSystem> jobs;
    std::unique_ptr<Physics3D::World> physics;
    std::unique_ptr<Navigation::NavMesh> nav;
    std::unique_ptr<Navigation::NavTileStreamer> navStream;
    // Updated by cell destructors, so declared before (destroyed after) the streamer.
    std::set<std::pair<int, int>> navRetry; // rejected navigation requests to retry
    std::size_t cellBodies = 0;             // bodies owned by resident cells
    std::unique_ptr<Navigation::Crowd> crowd;
    std::unique_ptr<AI::TrafficSystem> traffic;
    std::unique_ptr<World::WorldStreamer> streamer;
    Navigation::QueryFilter pedestrianFilter;
    // Player.
    PlayerMode mode = PlayerMode::OnFoot;
    Physics3D::CharacterId character = 0;
    Physics3D::VehicleId vehicle = 0;
    float facing = 0, cameraYaw = kPi / 2, steerSmooth = 0;
    Physics3D::VehicleInput lastVehicleInput;
    // Pedestrians.
    struct Pedestrian;
    struct Context {
        Impl *game;
        std::size_t index;
    };
    struct Pedestrian {
        Navigation::AgentId agent = 0;
        AI::Blackboard board;
        std::unique_ptr<AI::BehaviorInstance> brain;
        std::uint32_t rng = 1;
        Context context{nullptr, 0};
        std::unique_ptr<Animation::Animator> animator;
    };
    std::vector<Pedestrian> pedestrians;
    AI::BehaviorTree tree;
    std::vector<Vec3> pois;
    std::map<AI::CarId, Physics3D::BodyId> proxies;
    // Stable traffic-obstacle IDs. The player obstacle is updated each frame;
    // nearby pedestrian obstacles are retained while the actor stays inside
    // the road window and explicitly removed when it leaves.
    AI::TrafficSystem::ObstacleId playerObstacle = 0;
    bool hasPlayerObstacle = false;
    AI::TrafficSystem::ObstacleId parkedObstacle = 0;
    bool hasParkedObstacle = false;
    std::vector<std::pair<std::size_t, AI::TrafficSystem::ObstacleId>> pedestrianObstacles;
    // Time and weather.
    float hours = 17.5f;
    Render3D::WeatherSystem weather;
    bool raining = false;
    float weatherClock = 0;
    // Autopilot.
    bool autopilot = false;
    int phase = 0;
    std::size_t waypoint = 0;
    std::vector<Vec3> driveRoute, walkRoute;
    int stuckTicks = 0, stopTicks = 0, flippedTicks = 0, heldTicks = 0, pinnedTicks = 0,
        reverseTicks = 0;
    Vec3 lastProgress;
    // Graphics.
    std::array<std::unique_ptr<Render3D::Model>, 4> carModels;
    std::array<std::unique_ptr<Render3D::Model>, 3> buildingModels;
    std::unique_ptr<Render3D::Model> roofModel, trunkModel, crownModel, poleModel, lampHeadModel,
        chassisModel, cabinModel, wheelModel, walkerModel;
    std::unique_ptr<Animation::SkeletalStateMachine> playerAnimation;
    std::unique_ptr<Animation::FootPlacement> feet;
    std::size_t hips = 0;
    double stepStart = 0;

    explicit Impl(SandboxOptions o)
        : options(std::move(o)), layout(options.widthCells, options.depthCells),
          weather({.2f, 0, .05f, .2f}) {}
    World::Position Origin() const { return streamer->GetOrigin(); }
    Vec3 ToLocal(Vec3 global) const {
        return World::Position{global.x, global.y, global.z}.RelativeTo(Origin());
    }
    Vec3 ToGlobal(Vec3 local) const {
        const auto o = Origin();
        return {float(o.x + local.x), float(o.y + local.y), float(o.z + local.z)};
    }
    Physics3D::Pose PlayerPose(float alpha = 1) const {
        return mode == PlayerMode::Driving ? physics->Interpolate(vehicle, alpha)
                                           : physics->GetCharacterPose(character, alpha);
    }
    Vec3 PlayerGlobal() const { return ToGlobal(PlayerPose().position); }
    World::CellResource Upload(World::CellKey key,
                               const std::shared_ptr<const World::CellPayload> &p, Vec3 position) {
        const auto uploadStart = std::chrono::steady_clock::now();
        const auto u0 = SampleThread();
        auto cell = std::make_shared<CellState>();
        cell->key = key;
        cell->position = position;
        cell->physics = physics.get();
        Physics3D::BodyDesc ground;
        ground.shape.kind = Physics3D::Shape::Kind::HeightField;
        ground.shape.heightSamples = std::uint32_t(p->terrain.samples);
        ground.shape.heightSpacing = p->terrain.spacing;
        ground.shape.heights = p->terrain.heights;
        ground.pose.position = position;
        ground.friction = .9f;
        cell->bodies.push_back(physics->AddBody(ground));
        for (const auto &prop : p->typedProps) {
            Physics3D::BodyDesc b;
            b.pose.rotation = YawRotation(prop.yaw);
            Vec3 half = prop.halfExtents, centre = prop.position + Vec3{0, half.y, 0};
            if (prop.kind == World::PropKind::Tree) {
                half = {.2f, half.y * .7f, .2f};
                centre = prop.position + Vec3{0, half.y, 0};
            } else if (prop.kind == World::PropKind::Lamp) {
                half = {.08f, half.y, .08f};
            }
            b.shape.halfExtents = half;
            b.pose.position = position + centre;
            cell->bodies.push_back(physics->AddBody(b));
        }
        cell->owned = &cellBodies;
        const auto u1 = SampleThread();
        cellBodies += cell->bodies.size();
        cell->props = p->typedProps;
        cell->lamps = layout.Lamps(key.x, key.z);
        cell->nav = navStream.get();
        cell->navRetry = &navRetry;
        cell->unloadMilliseconds = &telemetry.streamUnloadMilliseconds;
        cell->unloadCount = &telemetry.streamUnloads;
        // A request refused under backpressure is retried until accepted (AUD-01).
        if (!navStream->Request({key.x, key.z}, std::make_shared<const Navigation::TileGeometry>(
                                                    layout.NavigationGeometry(key.x, key.z))))
            navRetry.insert({key.x, key.z});
        const auto u2 = SampleThread();
        std::size_t bytes = p->gpuBytes + p->terrain.heights.size() * 4 + cell->bodies.size() * 512;
        if (options.graphics) {
            for (const auto &data : p->terrainLods)
                cell->terrain.push_back(std::make_unique<Render3D::Model>(data));
            if (!p->aggregateProps.meshes.empty())
                cell->aggregate = std::make_unique<Render3D::Model>(p->aggregateProps);
            cell->lodErrors = p->lodErrors;
        }
        const auto u3 = SampleThread();
        telemetry.lastUpload = Describe("bodies", u0, u1) + "; " + Describe("navigation", u1, u2) +
                               "; " + Describe("gpu", u2, u3);
        telemetry.streamUploadMilliseconds += std::chrono::duration<double, std::milli>(
                                                  std::chrono::steady_clock::now() - uploadStart)
                                                  .count();
        return {cell, bytes};
    }
    void Rebase(Vec3 delta) {
        const auto start = std::chrono::steady_clock::now();
        physics->Rebase(delta);
        for (auto &r : streamer->GetResidentCells())
            static_cast<CellState *>(r.resource->owner.get())->position += -delta;
        telemetry.streamRebaseMilliseconds +=
            std::chrono::duration<double, std::milli>(std::chrono::steady_clock::now() - start)
                .count();
    }
    // The player's volume comes first (it drives rebasing). While on foot, a
    // small second volume keeps the parked car's ground resident so it cannot
    // fall through unloaded terrain.
    std::vector<World::StreamingVolume> Volumes() const {
        const auto p = PlayerGlobal();
        std::vector<World::StreamingVolume> v{
            {{p.x, p.y, p.z}, options.loadRadius, options.unloadRadius}};
        if (mode == PlayerMode::OnFoot && vehicle) {
            const auto c = ToGlobal(physics->GetPose(vehicle).position);
            v.push_back({{c.x, c.y, c.z}, 40, 72});
        }
        return v;
    }
    // Safety net: a car below the terrain or left on its roof is put back
    // upright on the ground (counted; expected never to trigger).
    void RecoverVehicle() {
        const auto s = physics->GetVehicleState(vehicle);
        const auto g = ToGlobal(s.chassis.position);
        const float ground = float(layout.Height(g.x, g.z));
        const bool below = g.y < ground - 3;
        const bool flipped = Rotate(s.chassis.rotation, Vec3{0, 1, 0}).y < .25f;
        flippedTicks = flipped ? flippedTicks + 1 : 0;
        if (!below && flippedTicks < 180)
            return;
        const float yaw = Yaw(Rotate(s.chassis.rotation, Vec3{0, 0, 1}));
        physics->Teleport(vehicle, {ToLocal({g.x, ground + 1.2f, g.z}), YawRotation(yaw)});
        physics->SetVelocity(vehicle, {});
        flippedTicks = 0;
        ++telemetry.recoveries;
    }
    // Main-thread streaming work for one tick: world Update(s), navigation
    // retries and publication. Waits for workers (deterministic settling) are
    // excluded; everything else is timed (AUD-02).
    void PumpStreaming(bool settle) {
        using Clock = std::chrono::steady_clock;
        double world = 0, navigation = 0;
        telemetry.streamRebaseMilliseconds = telemetry.streamUploadMilliseconds = 0;
        telemetry.streamUnloadMilliseconds = 0;
        telemetry.streamUnloads = 0;
        const double cpuStart = ThreadCpuMilliseconds();
        const auto usageStart = SampleThread();
        const auto timed = [](double &total, auto &&f) {
            const auto start = Clock::now();
            f();
            total += std::chrono::duration<double, std::milli>(Clock::now() - start).count();
        };
        const auto volumes = Volumes();
        const auto update = [&] {
            timed(world, [&] { telemetry.streaming = streamer->Update(volumes); });
            if (telemetry.streaming.failures)
                throw std::runtime_error("streaming failure: " + streamer->GetLastError());
        };
        const auto retry = [&](std::size_t limit) {
            timed(navigation, [&] {
                for (auto it = navRetry.begin(); it != navRetry.end() && limit > 0; --limit) {
                    const auto [x, z] = *it;
                    if (navStream->Request({x, z}, std::make_shared<const Navigation::TileGeometry>(
                                                       layout.NavigationGeometry(x, z))))
                        it = navRetry.erase(it);
                    else
                        break; // still at the in-flight bound
                }
            });
        };
        update();
        if (settle) {
            for (int i = 0; i < 8192; ++i) {
                jobs->WaitIdle();
                update();
                jobs->WaitIdle();
                timed(navigation, [&] { navStream->Pump(64); });
                retry(64);
                if (telemetry.streaming.pendingCells == 0 && navRetry.empty() &&
                    navStream->InFlight() == 0)
                    break;
            }
        } else {
            timed(navigation, [&] { navStream->Pump(2); });
            retry(2);
        }
        telemetry.navigation = navStream->GetTelemetry();
        if (telemetry.navigation.failed)
            throw std::runtime_error("navigation tile failure: " + telemetry.navigation.lastError);
        // Payload ceiling: streamed cells (resident + reserved), resident
        // navigation tiles, retained navigation inputs and a per-build output
        // reservation. Metadata, allocator/driver overhead and RSS are excluded.
        constexpr std::size_t kNavOutputReservation = 64u * 1024u;
        telemetry.navTileBytes = nav->GetTileBytes();
        telemetry.navRetries = navRetry.size();
        telemetry.streamBytes = telemetry.streaming.residentBytes +
                                telemetry.streaming.reservedBytes + telemetry.navTileBytes +
                                telemetry.navigation.inputBytes +
                                navStream->InFlight() * kNavOutputReservation;
        telemetry.streamMilliseconds = world + navigation;
        telemetry.streamCpuMilliseconds = ThreadCpuMilliseconds() - cpuStart;
        {
            const auto usageEnd = SampleThread();
            telemetry.streamVoluntarySwitches = usageEnd.voluntary - usageStart.voluntary;
            telemetry.streamInvoluntarySwitches = usageEnd.involuntary - usageStart.involuntary;
            telemetry.streamMinorFaults = usageEnd.minorFaults - usageStart.minorFaults;
            telemetry.streamMajorFaults = usageEnd.majorFaults - usageStart.majorFaults;
        }
        telemetry.streamWorldMilliseconds = world; // includes uploads and rebase callbacks
        telemetry.streamNavigationMilliseconds = navigation;
        telemetry.peakBytes = std::max(telemetry.peakBytes, telemetry.streamBytes);
        telemetry.peakStreamMilliseconds =
            std::max(telemetry.peakStreamMilliseconds, telemetry.streamMilliseconds);
    }
    // ---- pedestrians -------------------------------------------------------
    AI::Status Pick(std::size_t i, AI::ActionContext &c) {
        auto &ped = pedestrians[i];
        const auto target = pois[std::size_t(Hash01(ped.rng) * float(pois.size())) % pois.size()];
        c.blackboard.Set("pause", 1.5f + 4.5f * Hash01(ped.rng));
        return crowd->SetTarget(ped.agent, target) ? AI::Status::Success : AI::Status::Failure;
    }
    AI::Status Walk(std::size_t i, AI::ActionContext &c) {
        const auto s = crowd->Get(pedestrians[i].agent);
        if (s.motion == Navigation::AgentMotion::Arrived)
            return AI::Status::Success;
        if (s.motion == Navigation::AgentMotion::Blocked || c.elapsed > 150)
            return AI::Status::Failure;
        return AI::Status::Running;
    }
    AI::Status Flee(std::size_t i, AI::ActionContext &c) {
        if (c.entering) {
            const auto s = crowd->Get(pedestrians[i].agent);
            const Vec3 threat = c.blackboard.Get<Vec3>("threatPosition");
            Vec3 away{s.position.x - threat.x, 0, s.position.z - threat.z};
            if (Length(away) < .1f)
                away = {1, 0, 0};
            const auto target = s.position + Normalize(away) * 16;
            const auto snapped = nav->FindNearest(target, {6, 4, 6}, pedestrianFilter);
            crowd->SetTarget(pedestrians[i].agent, snapped.found ? snapped.position : target);
        }
        return AI::Status::Running;
    }
    void BuildTree() {
        const auto user = [](AI::ActionContext &c) { return static_cast<Context *>(c.user); };
        const auto threat = tree.Condition(
            [](const AI::Blackboard &bb, void *) { return bb.Get<bool>("threat"); }, "threat?");
        const auto flee = tree.Action(
            [user](AI::ActionContext &c) {
                auto *x = user(c);
                return x->game->Flee(x->index, c);
            },
            {}, "flee");
        const auto pick = tree.Action(
            [user](AI::ActionContext &c) {
                auto *x = user(c);
                return x->game->Pick(x->index, c);
            },
            {}, "pick-destination");
        const auto walk = tree.Action(
            [user](AI::ActionContext &c) {
                auto *x = user(c);
                return x->game->Walk(x->index, c);
            },
            {}, "walk");
        const auto linger = tree.Wait(3, "pause", "linger");
        tree.SetRoot(tree.ReactiveSelector({tree.ReactiveSequence({threat, flee}, "escape"),
                                            tree.Sequence({pick, walk, linger}, "stroll")},
                                           "pedestrian"));
        tree.Validate();
    }
    void SpawnPedestrians() {
        std::uint32_t rng = options.seed * 2654435761u + 17;
        for (int i = 0; i < options.pedestrians; ++i) {
            Pedestrian ped;
            ped.rng = rng + std::uint32_t(i) * 7919u + 1;
            for (int attempt = 0; attempt < 16 && !ped.agent; ++attempt) {
                const auto at =
                    pois[std::size_t(Hash01(ped.rng) * float(pois.size())) % pois.size()];
                Navigation::AgentParams params;
                params.maxSpeed = 1.1f + .6f * Hash01(ped.rng);
                ped.agent = crowd->Add(at, params);
            }
            if (!ped.agent)
                continue;
            ped.brain = std::make_unique<AI::BehaviorInstance>(tree);
            pedestrians.push_back(std::move(ped));
        }
        for (std::size_t i = 0; i < pedestrians.size(); ++i)
            pedestrians[i].context = {this, i};
        if (options.graphics && options.walker)
            for (auto &ped : pedestrians) {
                ped.animator = std::make_unique<Animation::Animator>(options.walker->rig,
                                                                     options.walker->clips);
                ped.animator->Play(1);
            }
    }
    void UpdatePedestrians(float dt) {
        const bool driving = mode == PlayerMode::Driving;
        const auto state = driving ? physics->GetVehicleState(vehicle) : Physics3D::VehicleState{};
        const Vec3 threat = driving ? ToGlobal(state.chassis.position) : Vec3{};
        crowd->SetFocus(PlayerGlobal());
        for (auto &ped : pedestrians) {
            const auto s = crowd->Get(ped.agent);
            const bool near = driving &&
                              std::hypot(s.position.x - threat.x, s.position.z - threat.z) < 14 &&
                              std::abs(state.forwardSpeed) > 3;
            ped.board.Set("threat", near);
            ped.board.Set("threatPosition", threat);
            if (s.lod != Navigation::AgentLod::Frozen)
                ped.brain->Tick(ped.board, dt, &ped.context);
        }
        telemetry.crowd = crowd->Update(dt);
    }
    // ---- traffic -------------------------------------------------------------
    void UpdateTraffic() {
        const auto player = PlayerGlobal();
        traffic->SetFocus(player);
        // Traffic yields to the player, except cars already crossing a junction
        // (they may be the very car the player is waiting behind). Keep one
        // stable obstacle and update its position instead of accumulating a
        // new obstacle every frame.
        if (!hasPlayerObstacle) {
            playerObstacle = traffic->AddObstacle(player, mode == PlayerMode::Driving ? 1.6f : .7f,
                                                  mode != PlayerMode::Driving);
            hasPlayerObstacle = true;
        } else {
            traffic->UpdateObstacle(playerObstacle, player,
                                    mode == PlayerMode::Driving ? 1.6f : .7f,
                                    mode != PlayerMode::Driving);
        }
        // A parked car is a persistent obstacle too. Add it once; the car's
        // pose does not change while the player is on foot, so traffic can
        // queue or pass it without creating another obstacle each frame.
        if (mode == PlayerMode::OnFoot && vehicle && !hasParkedObstacle) {
            parkedObstacle =
                traffic->AddObstacle(ToGlobal(physics->GetPose(vehicle).position), 1.4f);
            hasParkedObstacle = true;
        } else if (mode != PlayerMode::OnFoot && hasParkedObstacle) {
            traffic->RemoveObstacle(parkedObstacle);
            hasParkedObstacle = false;
        }
        std::vector<std::pair<float, std::size_t>> walkers;
        for (std::size_t i = 0; i < pedestrians.size(); ++i) {
            const auto s = crowd->Get(pedestrians[i].agent);
            const float d = std::hypot(s.position.x - player.x, s.position.z - player.z);
            if (d < 80 && layout.SurfaceAt(s.position.x, s.position.z) == World::Surface::Road)
                walkers.push_back({d, i});
        }
        std::sort(walkers.begin(), walkers.end(),
                  [](const auto &a, const auto &b) { return a.first < b.first; });
        if (walkers.size() > 32)
            walkers.resize(32);

        // Each nearby pedestrian owns one obstacle ID. Keep that ID while it
        // stays relevant, update its moving position, and explicitly remove it
        // when it leaves the window. This preserves persistent obstacle
        // lifetime without creating duplicates for moving actors.
        std::map<std::size_t, AI::TrafficSystem::ObstacleId> wanted;
        for (const auto &walker : walkers)
            wanted[walker.second] = 0;
        for (auto it = pedestrianObstacles.begin(); it != pedestrianObstacles.end();) {
            auto found = wanted.find(it->first);
            if (found == wanted.end()) {
                traffic->RemoveObstacle(it->second);
                it = pedestrianObstacles.erase(it);
            } else {
                found->second = it->second;
                ++it;
            }
        }
        for (const auto &walker : walkers) {
            auto &entry = wanted[walker.second];
            const auto &ped = pedestrians[walker.second];
            if (!entry) {
                entry = traffic->AddObstacle(crowd->Get(ped.agent).position, .6f);
                pedestrianObstacles.push_back({walker.second, entry});
            } else {
                traffic->UpdateObstacle(entry, crowd->Get(ped.agent).position, .6f);
            }
        }
        telemetry.traffic = traffic->Update(kDt);
        for (auto id : traffic->GetCars()) {
            const auto &car = traffic->Get(id);
            auto it = proxies.find(id);
            const Physics3D::Pose pose{ToLocal(car.position + Vec3{0, .75f, 0}),
                                       YawRotation(Yaw(car.forward))};
            if (car.lod == AI::TrafficLod::Near) {
                if (it == proxies.end()) {
                    Physics3D::BodyDesc b;
                    b.motion = Physics3D::Motion::Kinematic;
                    b.shape.halfExtents = {.9f, .7f, 2.15f};
                    b.pose = pose;
                    b.layer = kLayerTraffic;
                    proxies.emplace(id, physics->AddBody(b));
                } else
                    physics->MoveKinematic(it->second, pose);
            } else if (it != proxies.end()) {
                physics->RemoveBody(it->second);
                proxies.erase(it);
            }
        }
        telemetry.trafficProxies = proxies.size();
    }
    void SpawnTraffic() {
        traffic = std::make_unique<AI::TrafficSystem>(
            layout.Traffic(), AI::TrafficLodSettings{70, 260, 4}, options.seed);
        std::uint32_t rng = options.seed * 747796405u + 3;
        const auto &net = traffic->GetNetwork();
        std::vector<std::uint32_t> roads;
        for (std::uint32_t i = 0; i < net.lanes.size(); ++i)
            if (net.lanes[i].intersection < 0)
                roads.push_back(i);
        int spawned = 0;
        for (int attempt = 0; attempt < options.cars * 40 && spawned < options.cars; ++attempt) {
            const auto lane = roads[std::size_t(Hash01(rng) * float(roads.size())) % roads.size()];
            AI::DriverParams d;
            d.speedFactor = .8f + .35f * Hash01(rng);
            const float at = Hash01(rng) * (traffic->GetLaneLength(lane) - 2);
            // Keep the player's vehicle spot clear.
            const auto p = traffic->Sample(lane, at);
            if (Length(p - layout.VehicleSpawn()) < 25)
                continue;
            if (traffic->Spawn(lane, at, d))
                ++spawned;
        }
    }
    // ---- player -------------------------------------------------------------
    void SpawnPlayer() {
        Physics3D::CharacterSettings cs;
        cs.layer = kLayerPlayer;
        character = physics->AddCharacter({ToLocal(layout.PlayerSpawn()), {}}, cs);
        vehicle =
            physics->AddVehicle(CarDesc(ToLocal(layout.VehicleSpawn()), YawRotation(kPi / 2)));
        facing = kPi / 2;
    }
    void Control(SandboxInput in) {
        if (autopilot)
            in = Autopilot();
        cameraYaw += in.cameraTurn * kDt;
        if (mode == PlayerMode::OnFoot) {
            const Vec3 forward{std::sin(cameraYaw), 0, std::cos(cameraYaw)},
                right{-forward.z, 0, forward.x};
            Vec3 move = forward * in.moveY + right * in.moveX;
            const float length = Length(move);
            if (length > 1)
                move = move / length;
            const float speed = in.run ? 5.2f : 2.1f;
            physics->SetCharacterInput(character, move * speed, in.jump);
            if (length > .05f) {
                const float target = Yaw(move);
                float d = std::remainder(target - facing, 2 * kPi);
                facing += std::clamp(d, -10 * kDt, 10 * kDt);
                if (!autopilot)
                    cameraYaw += std::remainder(facing - cameraYaw, 2 * kPi) * .02f;
                else
                    cameraYaw = facing;
            }
            const auto pose = physics->GetCharacterPose(character);
            const auto car = physics->GetPose(vehicle);
            if (in.interact && Length(pose.position - car.position) < 4.5f) {
                physics->RemoveCharacter(character);
                character = 0;
                mode = PlayerMode::Driving;
                ++telemetry.enters;
            }
        } else {
            const auto s = physics->GetVehicleState(vehicle);
            lastVehicleInput = {std::clamp(in.throttle, -1.0f, 1.0f),
                                std::clamp(in.steer, -1.0f, 1.0f), std::clamp(in.brake, 0.0f, 1.0f),
                                std::clamp(in.handBrake, 0.0f, 1.0f)};
            physics->SetVehicleInput(vehicle, lastVehicleInput);
            const float heading = Yaw(Rotate(s.chassis.rotation, Vec3{0, 0, 1}));
            cameraYaw += std::remainder(heading - cameraYaw, 2 * kPi) * .08f;
            if (in.interact && std::abs(s.forwardSpeed) < 1.5f) {
                physics->SetVehicleInput(vehicle, {0, 0, 1, 1});
                const Vec3 side = Rotate(s.chassis.rotation, Vec3{2.3f, .6f, 0});
                Physics3D::CharacterSettings cs;
                cs.layer = kLayerPlayer;
                character = physics->AddCharacter({s.chassis.position + side, {}}, cs);
                facing = heading;
                mode = PlayerMode::OnFoot;
                ++telemetry.exits;
            }
        }
    }
    SandboxInput Autopilot() {
        SandboxInput in;
        const auto here = PlayerGlobal();
        const auto progress = [&](float threshold) {
            if (Length(here - lastProgress) > threshold) {
                lastProgress = here;
                stuckTicks = 0;
            } else if (++stuckTicks > 60 * 8) {
                ++waypoint; // skip an unreachable waypoint, keep the loop alive
                stuckTicks = 0;
            }
        };
        const auto walkTowards = [&](Vec3 target) {
            const Vec3 to{target.x - here.x, 0, target.z - here.z};
            float yaw = Yaw(to);
            // Blocked (e.g. by a car waiting for us): sidestep for a moment.
            if (stuckTicks > 90)
                yaw += (stuckTicks / 90) % 2 ? 1.3f : -1.3f;
            in.moveY = std::cos(yaw - cameraYaw);
            in.moveX = -std::sin(yaw - cameraYaw);
            in.run = true;
            return std::hypot(to.x, to.z);
        };
        // Mode changes take effect in Control after this returns: check the mode
        // first so an interaction is never repeated on the following tick.
        if (phase == 0 && mode == PlayerMode::Driving) {
            phase = 1;
            waypoint = 0;
        } else if (phase == 1 && mode == PlayerMode::OnFoot) {
            phase = 2;
            waypoint = 0;
        }
        if (phase == 0) { // walk to the car's driver side and get in
            const auto s = physics->GetVehicleState(vehicle);
            const auto door =
                ToGlobal(s.chassis.position + Rotate(s.chassis.rotation, {2.2f, 0, 0}));
            in.interact = walkTowards(door) < 2.5f;
            progress(.5f);
        } else if (phase == 1) { // drive the route
            const auto s = physics->GetVehicleState(vehicle);
            if (waypoint >= driveRoute.size()) {
                in.brake = 1;
                in.handBrake = 1;
                in.interact = std::abs(s.forwardSpeed) < 1;
                return in;
            }
            const auto target = ToLocal(driveRoute[waypoint]);
            const Vec3 local = Rotate(Conjugate(s.chassis.rotation), target - s.chassis.position);
            const float distance = std::hypot(local.x, local.z);
            if (distance < 9 || (distance < 18 && local.z < 0)) {
                ++waypoint;
                return Autopilot();
            }
            const float angle = std::atan2(local.x, local.z);
            float cruise = 21;
            if (waypoint + 1 < driveRoute.size()) {
                const Vec3 a = driveRoute[waypoint] - here,
                           b = driveRoute[waypoint + 1] - driveRoute[waypoint];
                const float turn =
                    std::acos(std::clamp(Dot(Normalize(Vec3{a.x, 0, a.z} + Vec3{0, 0, 1e-4f}),
                                             Normalize(Vec3{b.x, 0, b.z} + Vec3{0, 0, 1e-4f})),
                                         -1.0f, 1.0f));
                cruise = turn > .5f ? 6.5f : (turn > .15f ? 11 : 21);
            }
            if (layout.InTown(here.x, here.z, 40))
                cruise = std::min(cruise, 10.0f);
            // Adaptive cruise behind same-direction traffic only: crossing and
            // oncoming cars yield to the player, so waiting for them would
            // deadlock. After a long stop, creep forward regardless.
            const Vec3 heading = Rotate(s.chassis.rotation, Vec3{0, 0, 1});
            float follow = cruise;
            for (auto id : traffic->GetCars()) {
                const auto &car = traffic->Get(id);
                if (Dot(car.forward, heading) < .7f)
                    continue;
                const Vec3 rel = Rotate(Conjugate(s.chassis.rotation),
                                        ToLocal(car.position) - s.chassis.position);
                if (rel.z > 0 && rel.z < 35 && std::abs(rel.x) < 2.6f)
                    follow = std::min(follow, rel.z < 12 ? 0.0f : car.speed * .9f);
            }
            heldTicks = follow < .5f && std::abs(s.forwardSpeed) < .5f ? heldTicks + 1 : 0;
            cruise = heldTicks > 360 ? std::min(cruise, 3.0f) : follow;
            steerSmooth += (std::clamp(-angle * 2.2f, -1.0f, 1.0f) - steerSmooth) * .3f;
            in.steer = steerSmooth;
            const float v = s.forwardSpeed;
            in.throttle = std::clamp((cruise - v) * .35f, 0.0f, 1.0f);
            in.brake = v > cruise + 1.5f ? std::clamp((v - cruise) * .25f, 0.0f, 1.0f) : 0;
            // Pinned against something while trying to move: back off briefly.
            pinnedTicks = in.throttle > .5f && std::abs(v) < .3f ? pinnedTicks + 1 : 0;
            if (pinnedTicks > 180)
                reverseTicks = 75;
            if (reverseTicks > 0) {
                --reverseTicks;
                pinnedTicks = 0;
                in.throttle = -.8f;
                in.steer = -steerSmooth;
                in.brake = 0;
            }
            progress(1);
        } else if (phase == 2) { // walk the route on foot
            if (waypoint >= walkRoute.size()) {
                phase = 0;
                ++telemetry.laps;
                return Autopilot();
            }
            if (walkTowards(walkRoute[waypoint]) < 2.5f) {
                ++waypoint;
                return Autopilot();
            }
            progress(.5f);
        }
        return in;
    }
    // ---- time and weather -----------------------------------------------------
    void UpdateAtmosphere(float dt) {
        hours = std::fmod(hours + dt * 24 / (options.dayMinutes * 60), 24.0f);
        weatherClock += dt;
        if (weatherClock > options.dayMinutes * 60 / 6) { // a change every four game hours
            weatherClock = 0;
            raining = !raining;
            weather.SetTarget(raining ? Render3D::Weather{.9f, .8f, .35f, .6f}
                                      : Render3D::Weather{.2f, 0, .05f, .2f},
                              45);
        }
        weather.Update(dt);
    }
};
SandboxGame::SandboxGame(SandboxOptions options)
    : m_Impl(std::make_unique<Impl>(std::move(options))) {
    auto &p = *m_Impl;
    if (p.options.pedestrians < 0 || p.options.pedestrians > 1000 || p.options.cars < 0 ||
        p.options.cars > 1000 || !(p.options.dayMinutes > 0))
        throw std::invalid_argument("invalid sandbox options");
    p.hours = p.options.startHour;
    p.archive = std::make_shared<Assets::PackedArchive>(p.options.archive);
    if (p.archive->GetEntries().size() !=
        std::size_t(p.options.widthCells) * std::size_t(p.options.depthCells))
        throw std::runtime_error("archive does not match the OpenWorld layout size");
    p.jobs = std::make_unique<Jobs::JobSystem>(2);
    Physics3D::WorldConfig physics;
    physics.maxBodies = 16384;
    p.physics = std::make_unique<Physics3D::World>(physics);
    Navigation::NavMeshConfig navigation;
    navigation.maxTiles = 512;
    p.nav = std::make_unique<Navigation::NavMesh>(navigation);
    p.navStream = std::make_unique<Navigation::NavTileStreamer>(*p.nav, *p.jobs, 128);
    p.pedestrianFilter.areaCost[kAreaRoad] = 6;
    p.pedestrianFilter.areaCost[kAreaGrass] = 1.5f;
    World::StreamingConfig config;
    config.maxX = p.options.widthCells - 1;
    config.maxZ = p.options.depthCells - 1;
    config.maxResidentCells = 256;
    config.maxConcurrent = 4;
    config.maxUploadBytes = 1024u * 1024u;
    config.maxCellBytes = 2u * 1024u * 1024u;
    config.originThreshold = 384;
    config.originGrid = 256;
    // The 2 ms budget is wall-clock: a slower build or a loaded machine defers
    // unloads/rebases/uploads to later ticks. Deterministic runs (tests, soaks)
    // lift it so residency depends only on position; time is still measured.
    if (p.options.deterministic)
        config.mainThreadMilliseconds = 1e6;
    World::StreamingBackend backend;
    backend.upload = [&p](World::CellKey key,
                          const std::shared_ptr<const World::CellPayload> &payload,
                          Vec3 position) { return p.Upload(key, payload, position); };
    backend.rebase = [&p](Vec3 delta) { p.Rebase(delta); };
    p.streamer =
        std::make_unique<World::WorldStreamer>(p.archive, *p.jobs, std::move(backend), config);
    // The spawn area is resident (physics and navigation) before anything moves.
    const auto spawn = p.layout.PlayerSpawn();
    const World::Position focus{spawn.x, spawn.y, spawn.z};
    for (int i = 0; i < 4096; ++i) {
        p.telemetry.streaming =
            p.streamer->Update({{focus, p.options.loadRadius, p.options.unloadRadius}});
        p.jobs->WaitIdle();
        p.navStream->Pump(64);
        if (p.telemetry.streaming.residentCells > 0 && p.telemetry.streaming.pendingCells == 0 &&
            p.navStream->GetTelemetry().pending == 0)
            break;
    }
    if (p.telemetry.streaming.failures || p.navStream->GetTelemetry().failed)
        throw std::runtime_error("initial streaming failed: " + p.streamer->GetLastError());
    p.pois = p.layout.PedestrianPoints();
    p.crowd = std::make_unique<Navigation::Crowd>(
        *p.nav, 1024, Navigation::CrowdLodSettings{45, 220, 4, 48, .7f});
    p.crowd->SetFilter(p.pedestrianFilter);
    p.BuildTree();
    p.SpawnPlayer();
    p.SpawnPedestrians();
    p.SpawnTraffic();
    p.driveRoute = p.layout.DriveRoute();
    p.walkRoute = p.layout.WalkRoute();
    if (p.options.graphics) {
        const Vec3 carColours[4] = {
            {.75f, .1f, .08f}, {.1f, .25f, .7f}, {.85f, .85f, .82f}, {.15f, .15f, .16f}};
        for (std::size_t i = 0; i < 4; ++i)
            p.carModels[i] =
                std::make_unique<Render3D::Model>(Model(UnitBox(carColours[i]), .6f, .35f));
        p.buildingModels[0] =
            std::make_unique<Render3D::Model>(Model(UnitBox({.8f, .64f, .5f}), 0, .85f));
        p.buildingModels[1] =
            std::make_unique<Render3D::Model>(Model(UnitBox({.72f, .7f, .66f}), 0, .8f));
        p.buildingModels[2] =
            std::make_unique<Render3D::Model>(Model(UnitBox({.5f, .6f, .72f}), .2f, .35f));
        p.roofModel = std::make_unique<Render3D::Model>(Model(UnitRoof({.45f, .2f, .16f})));
        p.trunkModel = std::make_unique<Render3D::Model>(Model(UnitBox({.35f, .24f, .14f})));
        p.crownModel = std::make_unique<Render3D::Model>(Model(UnitBox({.18f, .42f, .16f})));
        p.poleModel = std::make_unique<Render3D::Model>(Model(UnitBox({.2f, .2f, .22f}), .5f, .4f));
        p.lampHeadModel =
            std::make_unique<Render3D::Model>(Model(UnitBox({1, .95f, .8f}), 0, .4f, {6, 4.8f, 3}));
        p.chassisModel =
            std::make_unique<Render3D::Model>(Model(UnitBox({.9f, .55f, .1f}), .7f, .3f));
        p.cabinModel =
            std::make_unique<Render3D::Model>(Model(UnitBox({.15f, .2f, .25f}), .3f, .1f));
        p.wheelModel =
            std::make_unique<Render3D::Model>(Model(UnitBox({.08f, .08f, .08f}), 0, .9f));
        if (p.options.walker) {
            p.walkerModel = std::make_unique<Render3D::Model>(*p.options.walker);
            p.playerAnimation = std::make_unique<Animation::SkeletalStateMachine>(
                p.options.walker->rig, p.options.walker->clips,
                std::vector<Animation::AnimationState>{
                    {"idle", 0, true, 1}, {"walk", 1, true, 1}, {"run", 2, true, 1}},
                std::vector<Animation::AnimationTransition>{
                    {"idle", "walk", "speed", Animation::AnimationTransition::Comparison::Greater,
                     .3f, .2f, 0},
                    {"walk", "idle", "speed", Animation::AnimationTransition::Comparison::Less, .2f,
                     .25f, 0},
                    {"walk", "run", "speed", Animation::AnimationTransition::Comparison::Greater,
                     3.6f, .2f, 0},
                    {"run", "walk", "speed", Animation::AnimationTransition::Comparison::Less, 3.2f,
                     .25f, 0}},
                "idle");
            const auto node = [&](const char *name) {
                for (std::size_t i = 0; i < p.options.walker->nodes.size(); ++i)
                    if (p.options.walker->nodes[i].name == name)
                        return i;
                throw std::runtime_error(std::string("walker joint missing: ") + name);
            };
            p.hips = node("Hips");
            Animation::FootPlacementSettings feet;
            feet.pelvis = p.hips;
            p.feet = std::make_unique<Animation::FootPlacement>(
                std::vector<Animation::FootLeg>{
                    {{node("LeftUpLeg"), node("LeftLeg"), node("LeftFoot")}, .08f},
                    {{node("RightUpLeg"), node("RightLeg"), node("RightFoot")}, .08f}},
                feet);
        }
    }
    p.lastProgress = p.PlayerGlobal();
}
SandboxGame::~SandboxGame() {
    if (m_Impl)
        Shutdown();
}
void SandboxGame::SetAutopilot(bool enabled) { m_Impl->autopilot = enabled; }
void SandboxGame::Step(const SandboxInput &input) {
    auto &p = *m_Impl;
    const auto start = std::chrono::steady_clock::now();
    const auto before = p.PlayerGlobal();
    p.UpdateAtmosphere(kDt);
    p.Control(input);
    p.UpdateTraffic();
    p.physics->Step();
    p.RecoverVehicle();
    if (p.telemetry.ticks % 2 == 0)
        p.UpdatePedestrians(2 * kDt);
    p.PumpStreaming(p.options.deterministic);
    if (p.options.graphics) {
        const auto player = p.PlayerGlobal();
        for (auto &ped : p.pedestrians) {
            if (!ped.animator)
                continue;
            const auto s = p.crowd->Get(ped.agent);
            if (std::hypot(s.position.x - player.x, s.position.z - player.z) > 70)
                continue;
            const float speed = std::hypot(s.velocity.x, s.velocity.z);
            if (speed > .2f && ped.animator->GetClip() != 1)
                ped.animator->Play(1, true, .25f);
            else if (speed <= .2f && ped.animator->GetClip() != 0)
                ped.animator->Play(0, true, .25f);
            ped.animator->Update(kDt * (speed > .2f ? std::max(.6f, speed / 1.4f) : 1));
        }
        if (p.playerAnimation && p.mode == PlayerMode::OnFoot) {
            const auto v = p.physics->GetVelocity(p.character);
            p.playerAnimation->SetParameter("speed", std::hypot(v.x, v.z));
            p.playerAnimation->Update(kDt);
        }
    }
    const auto after = p.PlayerGlobal();
    const double moved = std::hypot(double(after.x - before.x), double(after.z - before.z));
    if (moved < 50) // rebasing does not move the player in global space
        (p.mode == PlayerMode::Driving ? p.telemetry.driven : p.telemetry.walked) += moved;
    auto &t = p.telemetry;
    ++t.ticks;
    t.mode = p.mode;
    t.player = {after.x, after.y, after.z};
    const auto v = p.mode == PlayerMode::Driving ? p.physics->GetVelocity(p.vehicle)
                                                 : p.physics->GetVelocity(p.character);
    t.speed = Length(v);
    t.hours = p.hours;
    t.weather = p.weather.Get();
    t.wetness = p.weather.GetWetness();
    t.bodies = p.physics->GetBodyCount();
    // Every body is owned by a resident cell, a traffic proxy or the car.
    t.unaccountedBodies = std::int64_t(t.bodies) - std::int64_t(p.cellBodies) -
                          std::int64_t(p.proxies.size()) - (p.vehicle ? 1 : 0);
    t.autopilotWaypoint = p.waypoint;
    t.vehicles = p.physics->GetVehicleCount();
    t.characters = p.physics->GetCharacterCount();
    t.navTiles = p.nav->GetTileCount();
    t.pedestrians = p.crowd->GetCount();
    t.autopilotPhase = p.phase;
    t.stepMilliseconds =
        std::chrono::duration<double, std::milli>(std::chrono::steady_clock::now() - start).count();
    t.peakStepMilliseconds = std::max(t.peakStepMilliseconds, t.stepMilliseconds);
}
void SandboxGame::BuildFrame(Frame &f, float alpha, float aspect) {
    auto &p = *m_Impl;
    if (!p.options.graphics)
        throw std::logic_error("BuildFrame requires graphics");
    f.instances.clear();
    f.lighting = {};
    // Camera.
    const auto pose = p.PlayerPose(alpha);
    auto &cam = f.camera;
    cam.aspect = aspect;
    cam.nearPlane = .15f;
    cam.farPlane = 650;
    const Vec3 behind{-std::sin(p.cameraYaw), 0, -std::cos(p.cameraYaw)};
    if (p.mode == PlayerMode::Driving) {
        cam.target = pose.position + Vec3{0, 1.4f, 0};
        cam.position = cam.target + behind * 9.5f + Vec3{0, 2.6f, 0};
    } else {
        cam.target = pose.position + Vec3{0, .8f, 0};
        cam.position = cam.target + behind * 5.2f + Vec3{0, 1.6f, 0};
    }
    const auto viewport = 540;
    // Cells: terrain LOD, building instances near, HLOD proxies far.
    std::vector<Vec3> lamps;
    const auto add = [&](const Render3D::Model &model, Mat4 transform, Bounds3D occluder = {}) {
        for (auto i : model.Instances(transform)) {
            i.occluder = occluder;
            f.instances.push_back(i);
        }
    };
    for (const auto &r : p.streamer->GetResidentCells()) {
        auto &cell = *static_cast<CellState *>(r.resource->owner.get());
        if (cell.terrain.empty())
            continue;
        const float distance = Length(cell.position + Vec3{16, 0, 16} - cam.position);
        // Geometric error ignores the 2 m surface (road/sidewalk) colours, which
        // flattened roads would otherwise lose up close: pick by distance with
        // hysteresis, never coarser than the error-based choice requires.
        const std::size_t byError =
            World::SelectLod(cell.lodErrors, distance, cam.verticalFov, viewport, 2, cell.lod);
        const float nearSlack = cell.lod == 0 ? 8.0f : -8.0f,
                    farSlack = cell.lod <= 1 ? 8.0f : -8.0f;
        const std::size_t byDistance =
            distance < 110 + nearSlack ? 0 : (distance < 280 + farSlack ? 1 : 2);
        cell.lod = std::min(byError, byDistance);
        for (auto i : cell.terrain[cell.lod]->Instances(TRS(cell.position))) {
            i.castShadows = false; // terrain receives shadows; its skirts would streak the roads
            f.instances.push_back(i);
        }
        const bool far = cell.hlod.Update(distance);
        if (far) {
            if (cell.aggregate)
                add(*cell.aggregate, TRS(cell.position));
        } else
            for (const auto &prop : cell.props) {
                const Vec3 at = cell.position + prop.position;
                const auto rot = YawRotation(prop.yaw);
                const Vec3 h = prop.halfExtents;
                switch (prop.kind) {
                case World::PropKind::House:
                case World::PropKind::Block:
                case World::PropKind::Tower: {
                    const auto &model = *p.buildingModels[std::size_t(prop.kind)];
                    add(model, TRS(at + Vec3{0, h.y, 0}, rot, h), {{-1, -1, -1}, {1, 1, 1}});
                    if (prop.kind == World::PropKind::House)
                        add(*p.roofModel, TRS(at + Vec3{0, h.y * 2, 0}, rot,
                                              {h.x, std::max(.8f, h.x * .45f), h.z}));
                    break;
                }
                case World::PropKind::Tree:
                    add(*p.trunkModel,
                        TRS(at + Vec3{0, h.y * .35f, 0}, rot, {.18f, h.y * .35f, .18f}));
                    add(*p.crownModel, TRS(at + Vec3{0, h.y * 1.3f, 0}, YawRotation(prop.yaw + .4f),
                                           {h.x, h.y * .65f, h.z}));
                    break;
                case World::PropKind::Lamp:
                    add(*p.poleModel, TRS(at + Vec3{0, h.y, 0}, rot, {.07f, h.y, .07f}));
                    add(*p.lampHeadModel, TRS(at + Vec3{0, h.y * 2, 0}, rot, {.25f, .08f, .25f}));
                    break;
                }
            }
        for (const auto &lamp : cell.lamps)
            lamps.push_back(p.ToLocal(lamp.position));
    }
    // Traffic.
    for (auto id : p.traffic->GetCars()) {
        const auto &car = p.traffic->Get(id);
        if (car.lod == AI::TrafficLod::Far)
            continue;
        const Vec3 at = p.ToLocal(car.position);
        add(*p.carModels[std::size_t(id % 4)],
            TRS(at + Vec3{0, .75f, 0}, YawRotation(Yaw(car.forward)), {.9f, .55f, 2.15f}));
        add(*p.cabinModel,
            TRS(at + Vec3{0, 1.45f, -.3f}, YawRotation(Yaw(car.forward)), {.8f, .35f, 1.1f}));
    }
    // Pedestrians.
    const auto player = p.PlayerGlobal();
    if (p.walkerModel)
        for (auto &ped : p.pedestrians) {
            const auto s = p.crowd->Get(ped.agent);
            if (!ped.animator || std::hypot(s.position.x - player.x, s.position.z - player.z) > 70)
                continue;
            const float yaw = std::hypot(s.velocity.x, s.velocity.z) > .1f ? Yaw(s.velocity) : 0;
            const auto &pedPose = ped.animator->GetPose();
            for (auto i :
                 p.walkerModel->Instances(TRS(p.ToLocal(s.position), YawRotation(yaw)), &pedPose))
                f.instances.push_back(i);
        }
    // Player and vehicle.
    const auto vs = p.physics->GetVehicleState(p.vehicle, alpha);
    add(*p.chassisModel, TRS(vs.chassis.position, vs.chassis.rotation, {.9f, .42f, 2.1f}));
    add(*p.cabinModel, TRS(vs.chassis.position + Rotate(vs.chassis.rotation, {0, .7f, -.35f}),
                           vs.chassis.rotation, {.8f, .38f, 1.15f}));
    for (const auto &w : vs.wheels)
        add(*p.wheelModel, TRS(w.pose.position, w.pose.rotation, {.13f, .36f, .36f}));
    if (p.mode == PlayerMode::OnFoot && p.walkerModel && p.playerAnimation) {
        auto animated = p.playerAnimation->GetAnimator().GetPose();
        const auto model = TRS(pose.position - Vec3{0, .9f, 0}, YawRotation(p.facing));
        const Physics3D::BodyId ignore = p.character;
        p.feet->Apply(
            p.options.walker->rig, animated, model,
            [&](Vec3 from, Vec3 to) {
                const auto hit = p.physics->RayCast(from, to - from, ~0u, ignore);
                Animation::GroundProbe g;
                g.hit = hit.body != 0;
                g.position = hit.position;
                g.normal = hit.normal;
                return g;
            },
            kDt);
        for (auto i : p.walkerModel->Instances(model, &animated))
            f.instances.push_back(i);
    }
    // Atmosphere and lights.
    f.sky = Render3D::EvaluateSky(p.hours, p.weather.Get());
    f.settings.shadowResolution = 1024;
    // Low sun over large terrain triangles needs a stronger receiver bias.
    f.settings.shadowBias = .0025f;
    f.settings.shadowSlopeBias = .012f;
    f.settings.cascadeLambda = .8f;
    f.settings.volumetricFog = true;
    f.settings.fogMaxDistance = 600;
    f.settings.occlusionCulling = true;
    f.settings.bloomStrength = .06f;
    Render3D::ApplyAtmosphere(f.sky, p.weather.Get(), p.weather.GetWetness(), f.lighting,
                              f.settings);
    f.settings.fogDensity *= .45f; // kilometre-scale views: thinner than the defaults
    f.settings.fogSunScattering *= .6f;
    f.settings.exposure *= .85f;
    f.settings.time = float(p.telemetry.ticks) * kDt;
    const float night = 1 - f.sky.daylight;
    if (night > .3f) {
        std::sort(lamps.begin(), lamps.end(), [&](Vec3 a, Vec3 b) {
            return Length(a - cam.position) < Length(b - cam.position);
        });
        for (std::size_t i = 0; i < lamps.size() && i < 512; ++i)
            f.lighting.points.push_back(
                {lamps[i], {1, .78f, .5f}, 16 * std::min(1.0f, (night - .3f) * 3), 15});
        for (float side : {-.6f, .6f}) {
            Render3D::SpotLight head;
            head.position = vs.chassis.position + Rotate(vs.chassis.rotation, {side, .2f, 2.2f});
            head.direction = Rotate(vs.chassis.rotation, Vec3{0, -.15f, 1});
            head.color = {1, .95f, .85f};
            head.intensity = 60 * night;
            head.range = 40;
            head.innerAngle = .25f;
            head.outerAngle = .45f;
            head.shadow = false;
            f.lighting.spots.push_back(head);
        }
    }
    f.listener = pose.position;
    f.listenerForward = -behind;
    f.engineSource = vs.chassis.position;
    f.engineLoad =
        p.mode == PlayerMode::Driving
            ? std::clamp(.25f + p.lastVehicleInput.throttle * .6f + std::abs(vs.forwardSpeed) / 40,
                         0.0f, 1.0f)
            : .15f;
}
const SandboxTelemetry &SandboxGame::GetTelemetry() const noexcept { return m_Impl->telemetry; }
const Layout &SandboxGame::GetLayout() const noexcept { return m_Impl->layout; }
std::uint64_t SandboxGame::Hash() const {
    const auto &p = *m_Impl;
    std::uint64_t h = 1469598103934665603ull;
    const auto mix = [&](float v) {
        std::uint32_t bits;
        std::memcpy(&bits, &v, 4);
        h = (h ^ bits) * 1099511628211ull;
    };
    const auto player = p.PlayerGlobal();
    for (float v : {player.x, player.y, player.z})
        mix(v);
    const auto car = p.physics->GetPose(p.vehicle);
    for (float v : {car.position.x, car.position.y, car.position.z, car.rotation.w})
        mix(v);
    for (auto id : p.traffic->GetCars()) {
        const auto &c = p.traffic->Get(id);
        mix(c.position.x);
        mix(c.position.z);
    }
    for (const auto &ped : p.pedestrians) {
        const auto s = p.crowd->Get(ped.agent);
        mix(s.position.x);
        mix(s.position.z);
    }
    return h;
}
bool SandboxGame::Shutdown() {
    if (!m_Impl)
        return true;
    auto &p = *m_Impl;
    for (auto &ped : p.pedestrians)
        p.crowd->Remove(ped.agent);
    p.pedestrians.clear();
    p.crowd.reset();
    for (auto &[id, body] : p.proxies) {
        (void)id;
        p.physics->RemoveBody(body);
    }
    p.proxies.clear();
    p.traffic.reset();
    p.streamer->Shutdown();
    p.streamer.reset();
    p.jobs->Shutdown();
    p.navStream.reset();
    if (p.character)
        p.physics->RemoveCharacter(p.character);
    p.physics->RemoveVehicle(p.vehicle);
    const bool clean = p.physics->GetBodyCount() == 0 && p.physics->GetCharacterCount() == 0 &&
                       p.physics->GetVehicleCount() == 0 && p.nav->GetTileCount() == 0;
    p.physics->Shutdown();
    m_Impl.reset();
    return clean;
}
} // namespace OpenWorld
