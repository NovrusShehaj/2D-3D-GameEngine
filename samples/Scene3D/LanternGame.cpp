// LanternGame.cpp
// P18: Lantern Yard, the 3D vertical slice. See LanternGame.hpp.
#include "LanternGame.hpp"

#include "Engine/Animation/SkeletalAnimation.hpp"
#include "Engine/Assets/AssetManager.hpp"
#include "Engine/Audio/AudioSystem.hpp"
#include "Engine/Core/Log.hpp"
#include "Engine/Core/Profiler.hpp"
#include "Engine/Gameplay/GameStateStack.hpp"
#include "Engine/Gameplay/Interaction.hpp"
#include "Engine/Gameplay/SaveGame.hpp"
#include "Engine/Input/InputSystem.hpp"
#include "Engine/Math/Math3D.hpp"
#include "Engine/Physics3D/World.hpp"
#include "Engine/Platform/Window.hpp"
#include "Engine/Render/RenderDevice.hpp"
#include "Engine/Render2D/Camera2D.hpp"
#include "Engine/Render2D/SpriteBatch.hpp"
#include "Engine/Render2D/TextRenderer.hpp"
#include "Engine/Render3D/Renderer3D.hpp"
#include "Engine/Scene/Scene.hpp"
#include "Engine/Scene/SceneSerializer.hpp"
#include "Engine/UI/Canvas.hpp"
#include "Engine/UI/UIRenderer.hpp"

#include <algorithm>
#include <cmath>
#include <cstring>
#include <iomanip>
#include <limits>
#include <map>
#include <sstream>
#include <stdexcept>
#include <utility>

namespace Lantern {

using namespace Engine;
using Engine::Gameplay::GameState;
using Engine::Gameplay::GameStateStack;

namespace {

constexpr char kLevelPath[] = "scene3d/level.scene.json";
constexpr char kModelPath[] = "scene3d/models/humanoid.gltf";
constexpr std::int64_t kSaveSchema = 1;
constexpr float kViewWidth = 480.0f;
constexpr float kViewHeight = 270.0f;
constexpr float kWalkSpeed = 3.2f;
constexpr float kRunSpeed = 5.6f;
constexpr float kTurnRate = 2.4f;    // camera yaw, rad/s at full deflection
constexpr float kFacingRate = 12.0f; // character turn toward motion, rad/s
constexpr float kLanternRadius = 1.4f;
constexpr float kGateDrop = 3.2f;
constexpr float kGateSeconds = 1.5f;
constexpr float kFallLimit = -6.0f;
constexpr float kPi = 3.14159265358979f;
const char *const kLanternNames[kLanternCount] = {"A", "B", "C"};
const char *const kLanternIds[kLanternCount] = {"yard.lantern.a", "yard.lantern.b",
                                                "yard.lantern.c"};
const char *const kSoundNames[] = {"wind", "hum",  "chime", "gate",
                                   "step", "jump", "menu",  "victory"};

struct Hasher {
    std::uint64_t value = 1469598103934665603ull;
    void Mix(std::uint64_t v) {
        for (int i = 0; i < 8; ++i) {
            value ^= (v >> (i * 8)) & 0xFFu;
            value *= 1099511628211ull;
        }
    }
    void Mix(float f) {
        std::uint32_t bits = 0;
        std::memcpy(&bits, &f, sizeof(bits));
        Mix(static_cast<std::uint64_t>(bits));
    }
    void Mix(Vec3 v) {
        Mix(v.x);
        Mix(v.y);
        Mix(v.z);
    }
};

Vec3 Lerp(Vec3 a, Vec3 b, float t) { return a + (b - a) * t; }
float LengthXZ(Vec3 v) { return std::sqrt(v.x * v.x + v.z * v.z); }

float WrapAngle(float angle) {
    while (angle > kPi) {
        angle -= 2.0f * kPi;
    }
    while (angle < -kPi) {
        angle += 2.0f * kPi;
    }
    return angle;
}

float LerpAngle(float a, float b, float t) { return a + WrapAngle(b - a) * t; }

Quaternion YawRotation(float yaw) {
    return {0.0f, std::sin(yaw * 0.5f), 0.0f, std::cos(yaw * 0.5f)};
}

float YawOf(Quaternion q) {
    return std::atan2(2.0f * (q.w * q.y + q.x * q.z), 1.0f - 2.0f * (q.y * q.y + q.x * q.x));
}

// ---------------------------------------------------------------------------
// Level description (parsed from the scene JSON)
// ---------------------------------------------------------------------------

enum class Kind {
    Floor,
    Wall,
    Platform,
    Step,
    Pillar,
    Crate,
    Barrel,
    Plate,
    Gate,
    Lantern,
    Exit,
    Spawn,
    Lamp
};

struct Piece {
    Kind kind = Kind::Floor;
    Vec3 position;
    Quaternion rotation;
    Vec3 size{1, 1, 1};
    int lantern = -1;
};

struct LevelLayout {
    std::vector<Piece> pieces;
    std::array<Vec3, kLanternCount> lanterns{};
    Vec3 exit;
    float exitRadius = 1.2f;
    Vec3 spawn;
    float spawnYaw = 0.0f;
    Vec3 plate;
    Vec3 plateSize{2, 0.1f, 2};
    std::vector<Vec3> lamps;
};

bool KindFromTag(const std::string &tag, Kind &kind, int &lantern) {
    static const std::map<std::string, Kind> kinds = {
        {"floor", Kind::Floor},   {"wall", Kind::Wall},     {"platform", Kind::Platform},
        {"step", Kind::Step},     {"pillar", Kind::Pillar}, {"crate", Kind::Crate},
        {"barrel", Kind::Barrel}, {"plate", Kind::Plate},   {"gate", Kind::Gate},
        {"exit", Kind::Exit},     {"spawn", Kind::Spawn},   {"lamp", Kind::Lamp}};
    lantern = -1;
    if (tag.rfind("lantern:", 0) == 0) {
        for (std::size_t i = 0; i < kLanternCount; ++i) {
            if (tag.substr(8) == kLanternNames[i]) {
                kind = Kind::Lantern;
                lantern = static_cast<int>(i);
                return true;
            }
        }
        return false;
    }
    const auto found = kinds.find(tag);
    if (found == kinds.end()) {
        return false;
    }
    kind = found->second;
    return true;
}

bool ParseLevel(const Scene::Scene &definition, LevelLayout &layout, std::string &error) {
    layout = LevelLayout{};
    std::array<int, kLanternCount> lanterns{};
    int spawns = 0;
    int gates = 0;
    int plates = 0;
    int exits = 0;
    int crates = 0;
    for (const Scene::Entity entity : definition.GetEntities()) {
        const auto *tag = definition.Get<Scene::Tag>(entity);
        const auto *transform = definition.Get<Scene::Transform3D>(entity);
        if (tag == nullptr || transform == nullptr) {
            continue; // untagged helpers are allowed and ignored
        }
        Piece piece;
        if (!KindFromTag(tag->name, piece.kind, piece.lantern)) {
            error = "unknown level entity kind '" + tag->name + "'";
            return false;
        }
        piece.position = transform->position;
        piece.rotation = transform->rotation;
        piece.size = transform->scale;
        if (!IsFinite(piece.position) || !IsFinite(piece.size) || piece.size.x <= 0.01f ||
            piece.size.y <= 0.01f || piece.size.z <= 0.01f) {
            error = "level entity '" + tag->name + "' has an invalid transform";
            return false;
        }
        switch (piece.kind) {
        case Kind::Lantern:
            ++lanterns[static_cast<std::size_t>(piece.lantern)];
            layout.lanterns[static_cast<std::size_t>(piece.lantern)] = piece.position;
            break;
        case Kind::Spawn:
            ++spawns;
            layout.spawn = piece.position;
            layout.spawnYaw = YawOf(piece.rotation);
            break;
        case Kind::Gate:
            ++gates;
            break;
        case Kind::Plate:
            ++plates;
            layout.plate = piece.position;
            layout.plateSize = piece.size;
            break;
        case Kind::Exit:
            ++exits;
            layout.exit = piece.position;
            layout.exitRadius = std::max(0.5f, piece.size.x * 0.5f);
            break;
        case Kind::Crate:
            ++crates;
            break;
        case Kind::Lamp:
            layout.lamps.push_back(piece.position);
            break;
        default:
            break;
        }
        layout.pieces.push_back(piece);
    }
    for (std::size_t i = 0; i < kLanternCount; ++i) {
        if (lanterns[i] != 1) {
            error = std::string("level needs exactly one lantern:") + kLanternNames[i];
            return false;
        }
    }
    if (spawns != 1 || gates != 1 || plates != 1 || exits != 1 || crates < 1) {
        error = "level needs one spawn, gate, plate and exit and at least one crate";
        return false;
    }
    if (layout.lamps.size() > 4) {
        error = "at most four lamps are supported";
        return false;
    }
    return true;
}

// ---------------------------------------------------------------------------
// Procedural models (render only)
// ---------------------------------------------------------------------------

Render3D::Material MakeMaterial(Render::Color color, Vec3 emissive = {}, float roughness = 0.7f,
                                float metallic = 0.0f) {
    Render3D::Material material;
    material.baseColor = color;
    material.emissive = emissive;
    material.roughness = roughness;
    material.metallic = metallic;
    return material;
}

Render3D::ModelData BoxData(const Render3D::Material &material) {
    Render3D::ModelData data;
    Render3D::MeshData mesh;
    const Vec3 p[] = {{-.5f, -.5f, -.5f}, {.5f, -.5f, -.5f}, {-.5f, .5f, -.5f}, {.5f, .5f, -.5f},
                      {-.5f, -.5f, .5f},  {.5f, -.5f, .5f},  {-.5f, .5f, .5f},  {.5f, .5f, .5f}};
    const unsigned faces[6][4] = {{1, 3, 7, 5}, {4, 6, 2, 0}, {2, 6, 7, 3},
                                  {0, 1, 5, 4}, {5, 7, 6, 4}, {0, 2, 3, 1}};
    const Vec3 normals[] = {{1, 0, 0}, {-1, 0, 0}, {0, 1, 0}, {0, -1, 0}, {0, 0, 1}, {0, 0, -1}};
    for (std::size_t f = 0; f < 6; ++f) {
        const auto start = static_cast<std::uint32_t>(mesh.vertices.size());
        for (const auto i : faces[f]) {
            Render3D::Vertex vertex;
            vertex.position = p[i];
            vertex.normal = normals[f];
            mesh.vertices.push_back(vertex);
        }
        mesh.indices.insert(mesh.indices.end(),
                            {start, start + 1, start + 2, start, start + 2, start + 3});
    }
    data.meshes.push_back(mesh);
    data.materials.push_back(material);
    return data;
}

// Unit cylinder (diameter 1, height 1) around +Y.
Render3D::ModelData CylinderData(const Render3D::Material &material) {
    constexpr int kSegments = 20;
    Render3D::ModelData data;
    Render3D::MeshData mesh;
    for (int i = 0; i < kSegments; ++i) {
        const float a0 = 2.0f * kPi * static_cast<float>(i) / kSegments;
        const float a1 = 2.0f * kPi * static_cast<float>(i + 1) / kSegments;
        const Vec3 n0{std::cos(a0), 0, std::sin(a0)};
        const Vec3 n1{std::cos(a1), 0, std::sin(a1)};
        const auto start = static_cast<std::uint32_t>(mesh.vertices.size());
        const Vec3 corners[4] = {n0 * .5f + Vec3{0, -.5f, 0}, n1 * .5f + Vec3{0, -.5f, 0},
                                 n1 * .5f + Vec3{0, .5f, 0}, n0 * .5f + Vec3{0, .5f, 0}};
        const Vec3 cornerNormals[4] = {n0, n1, n1, n0};
        for (int c = 0; c < 4; ++c) {
            Render3D::Vertex vertex;
            vertex.position = corners[c];
            vertex.normal = cornerNormals[c];
            mesh.vertices.push_back(vertex);
        }
        mesh.indices.insert(mesh.indices.end(),
                            {start, start + 2, start + 1, start, start + 3, start + 2});
        for (const float y : {-.5f, .5f}) {
            const auto cap = static_cast<std::uint32_t>(mesh.vertices.size());
            const Vec3 normal{0, y > 0 ? 1.0f : -1.0f, 0};
            for (const Vec3 position :
                 {Vec3{0, y, 0}, n0 * .5f + Vec3{0, y, 0}, n1 * .5f + Vec3{0, y, 0}}) {
                Render3D::Vertex vertex;
                vertex.position = position;
                vertex.normal = normal;
                mesh.vertices.push_back(vertex);
            }
            if (y > 0) {
                mesh.indices.insert(mesh.indices.end(), {cap, cap + 2, cap + 1});
            } else {
                mesh.indices.insert(mesh.indices.end(), {cap, cap + 1, cap + 2});
            }
        }
    }
    data.meshes.push_back(mesh);
    data.materials.push_back(material);
    return data;
}

// Six faces of a simple sky: blue above the horizon, warm ground below.
std::vector<Vec3> SkyRadiance(int size) {
    std::vector<Vec3> radiance;
    radiance.reserve(static_cast<std::size_t>(6 * size * size));
    for (int face = 0; face < 6; ++face) {
        for (int y = 0; y < size; ++y) {
            for (int x = 0; x < size; ++x) {
                const float u = (static_cast<float>(x) + 0.5f) / static_cast<float>(size) * 2 - 1;
                const float v = (static_cast<float>(y) + 0.5f) / static_cast<float>(size) * 2 - 1;
                Vec3 d;
                switch (face) {
                case 0:
                    d = {1, -v, -u};
                    break;
                case 1:
                    d = {-1, -v, u};
                    break;
                case 2:
                    d = {u, 1, v};
                    break;
                case 3:
                    d = {u, -1, -v};
                    break;
                case 4:
                    d = {u, -v, 1};
                    break;
                default:
                    d = {-u, -v, -1};
                    break;
                }
                d = Normalize(d);
                const float up = std::max(0.0f, d.y);
                const Vec3 horizon{0.95f, 0.78f, 0.62f};
                const Vec3 zenith{0.22f, 0.42f, 0.85f};
                const Vec3 ground{0.18f, 0.14f, 0.12f};
                radiance.push_back(d.y >= 0
                                       ? Lerp(horizon, zenith, std::sqrt(up)) * 0.55f
                                       : Lerp(horizon * 0.3f, ground, std::min(1.0f, -d.y * 4)));
            }
        }
    }
    return radiance;
}

enum class Look {
    Floor,
    Wall,
    Stone,
    Pillar,
    Crate,
    Barrel,
    PlateOff,
    PlateOn,
    Gate,
    Pedestal,
    LampOff,
    LampOn,
    ExitClosed,
    ExitOpen,
    Count
};

Render3D::ModelData LookData(Look look) {
    switch (look) {
    case Look::Floor:
        return BoxData(MakeMaterial({0.42f, 0.40f, 0.36f, 1}, {}, 0.9f));
    case Look::Wall:
        return BoxData(MakeMaterial({0.72f, 0.62f, 0.48f, 1}, {}, 0.85f));
    case Look::Stone:
        return BoxData(MakeMaterial({0.55f, 0.55f, 0.58f, 1}, {}, 0.8f));
    case Look::Pillar:
        return BoxData(MakeMaterial({0.80f, 0.76f, 0.70f, 1}, {}, 0.6f));
    case Look::Crate:
        return BoxData(MakeMaterial({0.58f, 0.38f, 0.20f, 1}, {}, 0.75f));
    case Look::Barrel:
        return CylinderData(MakeMaterial({0.62f, 0.16f, 0.12f, 1}, {}, 0.5f, 0.2f));
    case Look::PlateOff:
        return BoxData(MakeMaterial({0.20f, 0.26f, 0.38f, 1}, {}, 0.4f, 0.6f));
    case Look::PlateOn:
        return BoxData(MakeMaterial({0.20f, 0.45f, 0.30f, 1}, {0.1f, 0.5f, 0.2f}, 0.4f, 0.6f));
    case Look::Gate:
        return BoxData(MakeMaterial({0.25f, 0.27f, 0.30f, 1}, {}, 0.35f, 0.9f));
    case Look::Pedestal:
        return BoxData(MakeMaterial({0.35f, 0.33f, 0.31f, 1}, {}, 0.7f));
    case Look::LampOff:
        return BoxData(MakeMaterial({0.15f, 0.13f, 0.10f, 1}, {}, 0.5f));
    case Look::LampOn:
        return BoxData(MakeMaterial({1.0f, 0.75f, 0.35f, 1}, {6.0f, 3.6f, 1.2f}, 0.4f));
    case Look::ExitClosed:
        return CylinderData(MakeMaterial({0.30f, 0.30f, 0.34f, 1}, {}, 0.6f));
    case Look::ExitOpen:
    default:
        return CylinderData(MakeMaterial({0.30f, 0.85f, 0.55f, 1}, {0.5f, 2.5f, 1.2f}, 0.3f));
    }
}

// Physics layers: 0 static/kinematic world, 1 dynamic props.
constexpr std::uint8_t kLayerWorld = 0;
constexpr std::uint8_t kLayerProps = 1;

} // namespace

// ---------------------------------------------------------------------------
// Runtime level
// ---------------------------------------------------------------------------

struct Prop {
    Physics3D::BodyId body = 0;
    Scene::Entity entity;
    Kind kind = Kind::Crate;
    Vec3 size{1, 1, 1};
};

struct Level {
    explicit Level(LevelLayout parsed) : layout(std::move(parsed)) {}
    LevelLayout layout;
    Physics3D::World world;
    Scene::Scene scene; // runtime transforms of dynamic props
    std::vector<Physics3D::TransformBinding> bindings;
    std::vector<Prop> props;
    std::size_t puzzleCrate = 0;
    Physics3D::BodyId gate = 0;
    Vec3 gateClosed;
    Vec3 gateSize{3, 3, 0.4f};
    Physics3D::CharacterId character = 0;
    std::vector<std::pair<Look, Mat4>> staticDraws; // fixed geometry, built once
};

// ---------------------------------------------------------------------------
// Impl
// ---------------------------------------------------------------------------

struct Game::Impl {
    explicit Impl(GameOptions gameOptions) : options(std::move(gameOptions)) {}

    GameOptions options;
    std::filesystem::path saveDirectory;

    ActionMap actions;
    ActionLatch latch;
    ActionFrame input;
    ActionRecording recording;

    GameStateStack stack;
    GameStats stats;
    std::uint64_t tick = 0;
    Hasher hash;
    std::uint64_t lastRunHash = 0;
    int victoryTicks = -1;
    bool quit = false;
    bool initialized = false;
    bool shutdown = false;

    std::unique_ptr<Assets::AssetManager> assets;
    Assets::AssetHandle<Assets::TextAsset> levelSource;
    Scene::Scene definition; // the editable level scene
    std::unique_ptr<Audio::AudioSystem> audio;
    bool audioIsNull = true;
    std::map<std::string, Assets::AssetHandle<Assets::AudioAsset>> sounds;
    Audio::VoiceId wind = 0;
    std::array<Audio::VoiceId, kLanternCount> hums{};

    Render3D::ModelData characterData;
    std::unique_ptr<Animation::SkeletalStateMachine> animation;
    Animation::Pose previousPose, currentPose;

    std::unique_ptr<Level> level;
    // Player and progress (simulation state).
    float yaw = 0.0f, previousYaw = 0.0f;
    float cameraYaw = 0.0f, previousCameraYaw = 0.0f;
    float speed = 0.0f;
    float stepDistance = 0.0f;
    bool grounded = false;
    std::array<bool, kLanternCount> lit{};
    bool gateOpen = false;
    float gateAmount = 0.0f;
    Vec3 checkpoint;
    float checkpointYaw = 0.0f;
    std::string toast;
    int toastTicks = 0;
    int playTicks = 0;
    Gameplay::InteractionAdmission interactions;
    std::uint64_t interactionSequence = 0;

    // These are automatic overlap sensors, not ray-based use interactions.
    // The sensor predicate supplies both reach and visibility for triggers.
    bool AdmitTrigger(std::string_view target, bool available, bool inside) {
        if (!available || !inside ||
            interactionSequence == std::numeric_limits<std::uint64_t>::max())
            return false;
        const Gameplay::InteractionCommand command{"yard.player", std::string(target),
                                                   Gameplay::InteractionKind::Trigger, tick,
                                                   ++interactionSequence};
        const Gameplay::InteractionObservation observed{command.target, available, inside,
                                                        true,           {},        false};
        return interactions.Admit(command, tick, observed) == Gameplay::InteractionResult::Accepted;
    }

    bool AdmitToastExpiry() {
        if (interactionSequence == std::numeric_limits<std::uint64_t>::max())
            return false;
        const Gameplay::InteractionCommand command{"yard.player", "yard.toast",
                                                   Gameplay::InteractionKind::TimerElapsed, tick,
                                                   ++interactionSequence};
        const Gameplay::InteractionObservation observed{command.target, true, true,
                                                        true,           {},   toastTicks == 1};
        return interactions.Admit(command, tick, observed) == Gameplay::InteractionResult::Accepted;
    }

    // Rendering (absent when options.render is false or there is no context).
    Render::RenderDevice *device = nullptr;
    std::unique_ptr<Render::RenderDevice> ownedDevice;
    Render2D::SpriteBatch batch;
    Render2D::TextRenderer text;
    UI::UIRenderer ui;
    Render2D::Camera2D uiCamera;
    std::unique_ptr<Render3D::Renderer3D> renderer;
    std::array<std::unique_ptr<Render3D::Model>, static_cast<std::size_t>(Look::Count)> looks;
    std::unique_ptr<Render3D::Model> characterModel;
    Render3D::Camera3D camera;
    Render3D::RenderSettings settings;
    Render3D::FrameStatistics lastStats;
    bool hasStats = false;
    bool showColliders = false;
    float renderAlpha = 1.0f;
    double renderClock = 0.0;

    bool Rendering() const noexcept { return device != nullptr; }
    std::filesystem::path SavePath() const { return saveDirectory / "yard.save"; }

    void DefineActions();
    void ApplyDefaultBindings();
    void LoadSounds();
    void PlaySound(const char *name);
    void PlaySpatial(const char *name, Vec3 position, bool loop = false,
                     Audio::VoiceId *voice = nullptr);
    void StopLevelAudio();
    void StartWind();

    bool LoadDefinition(const std::string &json, LevelLayout &layout, std::string &error);
    void BuildLevel(LevelLayout layout);
    void StartRun(const Gameplay::SaveData *resume);
    void UnloadLevel();
    void RespawnCharacter(Vec3 feet, float facing);
    void LightLantern(std::size_t index, bool announce);
    void OpenGate(bool announce);
    void SaveProgress();
    bool HasContinue() const;
    void SimulatePlay(float dt);
    void HashTick();
    UI::NavigationInput Navigation() const {
        UI::NavigationInput navigation;
        navigation.up = input.WasPressed(UiUp);
        navigation.down = input.WasPressed(UiDown);
        navigation.confirm = input.WasPressed(UiConfirm);
        navigation.cancel = input.WasPressed(UiBack);
        return navigation;
    }

    // Rendering helpers.
    void CreateRenderResources();
    void DestroyRenderResources() noexcept;
    Vec3 PlayerFeet(float alpha) const;
    void UpdateCamera(float alpha, bool title, int width, int height);
    void DrawWorld(int width, int height, bool title);
    void DrawText(const std::string &message, Vec2 position, float scale = 1.0f,
                  Render::Color color = {1, 1, 1, 1});
    void DrawCentred(const std::string &message, float y, float scale = 1.0f,
                     Render::Color color = {1, 1, 1, 1});
    void DrawCanvas(const UI::Canvas &canvas, int layer);
    void DrawHud();
};

// ---------------------------------------------------------------------------
// Actions and audio
// ---------------------------------------------------------------------------

void Game::Impl::DefineActions() {
    const ActionId ids[] = {
        actions.AddAction("move_x", ActionType::Axis, 0.25f),
        actions.AddAction("move_y", ActionType::Axis, 0.25f),
        actions.AddAction("turn", ActionType::Axis, 0.25f),
        actions.AddAction("jump", ActionType::Button),
        actions.AddAction("run", ActionType::Button),
        actions.AddAction("pause", ActionType::Button),
        actions.AddAction("ui_up", ActionType::Button, 0.5f),
        actions.AddAction("ui_down", ActionType::Button, 0.5f),
        actions.AddAction("ui_confirm", ActionType::Button),
        actions.AddAction("ui_back", ActionType::Button),
    };
    for (std::size_t i = 0; i < ActionCount; ++i) {
        if (ids[i] != static_cast<ActionId>(i)) {
            throw std::logic_error("lantern action ids out of order");
        }
    }
    ApplyDefaultBindings();
}

void Game::Impl::ApplyDefaultBindings() {
    using B = InputBinding;
    actions.SetBindings(MoveX, {B::FromKey(Key::A, -1.0f), B::FromKey(Key::D, 1.0f),
                                B::FromKey(Key::Left, -1.0f), B::FromKey(Key::Right, 1.0f),
                                B::FromGamepadAxis(GamepadAxis::LeftX, 1.0f)});
    actions.SetBindings(MoveY, {B::FromKey(Key::W, 1.0f), B::FromKey(Key::S, -1.0f),
                                B::FromKey(Key::Up, 1.0f), B::FromKey(Key::Down, -1.0f),
                                B::FromGamepadAxis(GamepadAxis::LeftY, -1.0f)});
    actions.SetBindings(Turn, {B::FromKey(Key::Q, -1.0f), B::FromKey(Key::E, 1.0f),
                               B::FromGamepadAxis(GamepadAxis::RightX, 1.0f)});
    actions.SetBindings(Jump, {B::FromKey(Key::Space), B::FromGamepadButton(GamepadButton::A)});
    actions.SetBindings(Run, {B::FromKey(Key::LeftShift), B::FromKey(Key::RightShift),
                              B::FromGamepadButton(GamepadButton::RightBumper)});
    actions.SetBindings(Pause, {B::FromKey(Key::Escape), B::FromKey(Key::P),
                                B::FromGamepadButton(GamepadButton::Start)});
    actions.SetBindings(UiUp, {B::FromKey(Key::Up), B::FromKey(Key::W),
                               B::FromGamepadButton(GamepadButton::DpadUp),
                               B::FromGamepadAxis(GamepadAxis::LeftY, -1.0f)});
    actions.SetBindings(UiDown, {B::FromKey(Key::Down), B::FromKey(Key::S),
                                 B::FromGamepadButton(GamepadButton::DpadDown),
                                 B::FromGamepadAxis(GamepadAxis::LeftY, 1.0f)});
    actions.SetBindings(UiConfirm,
                        {B::FromKey(Key::Enter), B::FromKey(Key::Space), B::FromKey(Key::KpEnter),
                         B::FromGamepadButton(GamepadButton::A)});
    actions.SetBindings(UiBack, {B::FromKey(Key::Escape), B::FromKey(Key::Backspace),
                                 B::FromGamepadButton(GamepadButton::B)});
}

void Game::Impl::LoadSounds() {
    for (const char *name : kSoundNames) {
        sounds[name] =
            assets->Load<Assets::AudioAsset>(std::string("scene3d/audio/") + name + ".wav");
    }
}

void Game::Impl::PlaySound(const char *name) {
    const auto found = sounds.find(name);
    if (audio && found != sounds.end()) {
        if (const Assets::AudioAsset *asset = assets->Get(found->second)) {
            audio->Play(*asset, Audio::Bus::SFX);
        }
    }
}

void Game::Impl::PlaySpatial(const char *name, Vec3 position, bool loop, Audio::VoiceId *voice) {
    const auto found = sounds.find(name);
    if (!audio || found == sounds.end()) {
        return;
    }
    if (const Assets::AudioAsset *asset = assets->Get(found->second)) {
        const Audio::VoiceId id =
            audio->PlaySpatial(*asset, {position, 1.5f, 40.0f, 1.0f}, Audio::Bus::SFX, loop);
        if (voice != nullptr) {
            *voice = id;
        }
    }
}

void Game::Impl::StartWind() {
    if (!audio || wind != 0) {
        return;
    }
    if (const Assets::AudioAsset *asset = assets->Get(sounds["wind"])) {
        wind = audio->Play(*asset, Audio::Bus::Music, true);
    }
}

void Game::Impl::StopLevelAudio() {
    if (!audio) {
        return;
    }
    for (Audio::VoiceId &voice : hums) {
        if (voice != 0) {
            audio->Stop(voice);
            voice = 0;
        }
    }
}

// ---------------------------------------------------------------------------
// Level building
// ---------------------------------------------------------------------------

bool Game::Impl::LoadDefinition(const std::string &json, LevelLayout &layout, std::string &error) {
    Scene::Scene scratch;
    if (!Scene::SceneSerializer::Load(json, scratch, error)) {
        return false;
    }
    if (!ParseLevel(scratch, layout, error)) {
        return false;
    }
    return Scene::SceneSerializer::Load(json, definition, error);
}

void Game::Impl::BuildLevel(LevelLayout layout) {
    UnloadLevel();
    auto built = std::make_unique<Level>(std::move(layout));
    Level &lv = *built;
    Physics3D::World &world = lv.world;
    world.SetLayerCollision(kLayerWorld, kLayerProps, true);
    world.SetLayerCollision(kLayerProps, kLayerProps, true);
    const auto addStatic = [&](const Piece &piece, Physics3D::Shape shape) {
        Physics3D::BodyDesc desc;
        desc.shape = std::move(shape);
        desc.pose = {piece.position, piece.rotation};
        desc.layer = kLayerWorld;
        return world.AddBody(desc);
    };
    const auto box = [](Vec3 size) {
        Physics3D::Shape shape;
        shape.kind = Physics3D::Shape::Kind::Box;
        shape.halfExtents = size * 0.5f;
        return shape;
    };
    float bestPlateDistance = 1e9f;
    for (const Piece &piece : lv.layout.pieces) {
        const Mat4 transform = TRS(piece.position, piece.rotation, piece.size);
        switch (piece.kind) {
        case Kind::Floor:
            addStatic(piece, box(piece.size));
            lv.staticDraws.push_back({Look::Floor, transform});
            break;
        case Kind::Wall:
            addStatic(piece, box(piece.size));
            lv.staticDraws.push_back({Look::Wall, transform});
            break;
        case Kind::Platform:
        case Kind::Step:
            addStatic(piece, box(piece.size));
            lv.staticDraws.push_back({Look::Stone, transform});
            break;
        case Kind::Pillar:
            addStatic(piece, box(piece.size));
            lv.staticDraws.push_back({Look::Pillar, transform});
            break;
        case Kind::Plate:
            addStatic(piece, box(piece.size));
            break; // drawn per frame (on/off)
        case Kind::Lantern: {
            Piece pedestal = piece;
            pedestal.position = piece.position + Vec3{0, 0.5f, 0};
            pedestal.size = {0.5f, 1.0f, 0.5f};
            addStatic(pedestal, box(pedestal.size));
            lv.staticDraws.push_back({Look::Pedestal, TRS(pedestal.position, {}, pedestal.size)});
            break;
        }
        case Kind::Crate:
        case Kind::Barrel: {
            Physics3D::BodyDesc desc;
            if (piece.kind == Kind::Crate) {
                desc.shape = box(piece.size);
                desc.mass = 6.0f;
            } else {
                desc.shape.kind = Physics3D::Shape::Kind::Cylinder;
                desc.shape.radius = piece.size.x * 0.5f;
                desc.shape.halfHeight = piece.size.y * 0.5f;
                desc.mass = 4.0f;
            }
            desc.pose = {piece.position, piece.rotation};
            desc.motion = Physics3D::Motion::Dynamic;
            desc.layer = kLayerProps;
            desc.friction = 0.6f;
            Prop prop;
            prop.body = world.AddBody(desc);
            prop.kind = piece.kind;
            prop.size = piece.size;
            prop.entity = lv.scene.CreateEntity();
            lv.scene.Add(prop.entity,
                         Scene::Transform3D{piece.position, piece.rotation, piece.size});
            lv.bindings.push_back({prop.body, prop.entity});
            if (piece.kind == Kind::Crate) {
                const Vec3 offset = piece.position - lv.layout.plate;
                const float distance = LengthXZ(offset);
                if (distance < bestPlateDistance) {
                    bestPlateDistance = distance;
                    lv.puzzleCrate = lv.props.size();
                }
            }
            lv.props.push_back(prop);
            break;
        }
        case Kind::Gate: {
            Physics3D::BodyDesc desc;
            desc.shape = box(piece.size);
            desc.pose = {piece.position, piece.rotation};
            desc.motion = Physics3D::Motion::Kinematic;
            desc.layer = kLayerWorld;
            lv.gate = world.AddBody(desc);
            lv.gateClosed = piece.position;
            lv.gateSize = piece.size;
            break;
        }
        case Kind::Exit:
        case Kind::Spawn:
        case Kind::Lamp:
            break;
        }
    }
    level = std::move(built);
}

void Game::Impl::UnloadLevel() {
    StopLevelAudio();
    if (level) {
        level->world.Shutdown();
        level->scene.Clear();
        level.reset();
    }
}

void Game::Impl::RespawnCharacter(Vec3 feet, float facing) {
    Level &lv = *level;
    if (lv.character != 0) {
        lv.world.RemoveCharacter(lv.character);
    }
    Physics3D::CharacterSettings character;
    character.jumpSpeed = 5.2f;
    lv.character = lv.world.AddCharacter({feet + Vec3{0, 0.9f, 0}, {}}, character);
    yaw = previousYaw = facing;
    speed = 0.0f;
    stepDistance = 0.0f;
}

void Game::Impl::StartRun(const Gameplay::SaveData *resume) {
    LevelLayout layout;
    std::string error;
    const Assets::TextAsset *source = assets->Get(levelSource);
    if (source == nullptr || !LoadDefinition(source->GetText(), layout, error)) {
        throw std::runtime_error("level " + std::string(kLevelPath) + ": " + error);
    }
    BuildLevel(std::move(layout));
    interactions.Reset();
    interactionSequence = 0;
    lit = {};
    gateOpen = false;
    gateAmount = 0.0f;
    toast.clear();
    toastTicks = 0;
    playTicks = 0;
    checkpoint = level->layout.spawn;
    checkpointYaw = level->layout.spawnYaw;
    cameraYaw = previousCameraYaw = level->layout.spawnYaw;
    if (resume != nullptr) {
        const auto mask = resume->GetInt("lanterns", 0);
        checkpoint = {static_cast<float>(resume->GetNumber("checkpoint.x", checkpoint.x)),
                      static_cast<float>(resume->GetNumber("checkpoint.y", checkpoint.y)),
                      static_cast<float>(resume->GetNumber("checkpoint.z", checkpoint.z))};
        checkpointYaw = static_cast<float>(resume->GetNumber("checkpoint.yaw", checkpointYaw));
        cameraYaw = previousCameraYaw =
            static_cast<float>(resume->GetNumber("camera.yaw", cameraYaw));
        stats.jumps = static_cast<int>(resume->GetInt("jumps", 0));
        stats.respawns = static_cast<int>(resume->GetInt("respawns", 0));
        playTicks = static_cast<int>(resume->GetInt("play.ticks", 0));
        if (resume->GetBool("gate", false)) {
            OpenGate(false);
            gateAmount = 1.0f;
            level->world.Teleport(level->gate, {level->gateClosed - Vec3{0, kGateDrop, 0}, {}});
        }
        for (std::size_t i = 0; i < kLanternCount; ++i) {
            if (((mask >> i) & 1) != 0) {
                LightLantern(i, false);
            }
        }
    }
    RespawnCharacter(checkpoint, checkpointYaw);
    {
        animation = std::make_unique<Animation::SkeletalStateMachine>(
            characterData.rig, characterData.clips,
            std::vector<Animation::AnimationState>{
                {"idle", 0, true, 1.0f}, {"walk", 1, true, 1.0f}, {"run", 2, true, 1.0f}},
            std::vector<Animation::AnimationTransition>{
                {"idle", "walk", "speed", Animation::AnimationTransition::Comparison::Greater, 0.2f,
                 0.15f, 0},
                {"walk", "idle", "speed", Animation::AnimationTransition::Comparison::Less, 0.2f,
                 0.2f, 0},
                {"walk", "run", "speed", Animation::AnimationTransition::Comparison::Greater, 4.4f,
                 0.2f, 0},
                {"run", "walk", "speed", Animation::AnimationTransition::Comparison::Less, 4.4f,
                 0.2f, 0}},
            "idle");
        previousPose = currentPose = animation->GetAnimator().GetPose();
    }
}

void Game::Impl::LightLantern(std::size_t index, bool announce) {
    if (lit[index]) {
        return;
    }
    lit[index] = true;
    const Vec3 lamp = level->layout.lanterns[index] + Vec3{0, 1.3f, 0};
    PlaySpatial("hum", lamp, true, &hums[index]);
    if (announce) {
        ++stats.lanternsLit;
        PlaySpatial("chime", lamp);
        const int count = static_cast<int>(std::count(lit.begin(), lit.end(), true));
        toast = count == static_cast<int>(kLanternCount)
                    ? "ALL LANTERNS LIT - THE EXIT IS OPEN"
                    : "LANTERN " + std::to_string(count) + " OF 3 LIT";
        toastTicks = 180;
    }
}

void Game::Impl::OpenGate(bool announce) {
    if (gateOpen) {
        return;
    }
    gateOpen = true;
    if (announce) {
        stats.gateOpened = true;
        PlaySpatial("gate", level->gateClosed);
        toast = "THE GATE GRINDS OPEN";
        toastTicks = 180;
    }
}

void Game::Impl::SaveProgress() {
    Gameplay::SaveData data;
    data.SetInt("schema", kSaveSchema);
    std::int64_t mask = 0;
    for (std::size_t i = 0; i < kLanternCount; ++i) {
        mask |= lit[i] ? (std::int64_t{1} << i) : 0;
    }
    data.SetInt("lanterns", mask);
    data.SetBool("gate", gateOpen);
    data.SetNumber("checkpoint.x", checkpoint.x);
    data.SetNumber("checkpoint.y", checkpoint.y);
    data.SetNumber("checkpoint.z", checkpoint.z);
    data.SetNumber("checkpoint.yaw", checkpointYaw);
    data.SetNumber("camera.yaw", cameraYaw);
    data.SetInt("jumps", stats.jumps);
    data.SetInt("respawns", stats.respawns);
    data.SetInt("play.ticks", playTicks);
    std::string error;
    if (Gameplay::SaveFile::Write(SavePath(), data, error)) {
        ++stats.saves;
    } else {
        Log::Error("[lantern] save failed: ", error);
    }
}

bool Game::Impl::HasContinue() const {
    Gameplay::SaveData data;
    const auto result = Gameplay::SaveFile::Read(SavePath(), data);
    if (!result.Ok()) {
        if (result.status != Gameplay::SaveStatus::NotFound) {
            Log::Warning("[lantern] save unavailable: ", result.error);
        }
        return false;
    }
    return data.GetInt("schema", 0) == kSaveSchema;
}

// ---------------------------------------------------------------------------
// Simulation
// ---------------------------------------------------------------------------

void Game::Impl::SimulatePlay(float dt) {
    ENGINE_PROFILE_SCOPE("Lantern simulation");
    Level &lv = *level;
    ++playTicks;
    previousYaw = yaw;
    previousCameraYaw = cameraYaw;
    cameraYaw = WrapAngle(cameraYaw + input.GetValue(Turn) * kTurnRate * dt);

    // Camera-relative motion: yaw 0 looks toward -Z.
    const Vec3 forward{-std::sin(cameraYaw), 0.0f, -std::cos(cameraYaw)};
    const Vec3 right{std::cos(cameraYaw), 0.0f, -std::sin(cameraYaw)};
    Vec3 desired = forward * input.GetValue(MoveY) + right * input.GetValue(MoveX);
    const float magnitude = LengthXZ(desired);
    if (magnitude > 1.0f) {
        desired = desired / magnitude;
    }
    const float maxSpeed = input.IsDown(Run) ? kRunSpeed : kWalkSpeed;
    const Vec3 velocity = desired * maxSpeed;
    speed = LengthXZ(velocity);
    const bool jump = input.WasPressed(Jump) && grounded;
    if (jump) {
        ++stats.jumps;
        PlaySound("jump");
    }
    lv.world.SetCharacterInput(lv.character, velocity, jump);

    // Gate: slides into the floor once unlocked.
    if (gateOpen && gateAmount < 1.0f) {
        gateAmount = std::min(1.0f, gateAmount + dt / kGateSeconds);
        lv.world.MoveKinematic(lv.gate, {lv.gateClosed - Vec3{0, kGateDrop * gateAmount, 0}, {}});
    }
    {
        ENGINE_PROFILE_SCOPE("Physics3D step");
        lv.world.Step();
    }
    const Physics3D::Pose pose = lv.world.GetCharacterPose(lv.character);
    const Vec3 feet = pose.position - Vec3{0, 0.9f, 0};
    grounded = lv.world.IsCharacterGrounded(lv.character);
    if (speed > 0.1f) {
        const float target = std::atan2(velocity.x, velocity.z);
        const float delta = WrapAngle(target - yaw);
        const float stepAngle = kFacingRate * dt;
        yaw = WrapAngle(yaw + std::clamp(delta, -stepAngle, stepAngle));
    }
    if (animation) {
        animation->SetParameter("speed", speed);
        animation->Update(dt);
        previousPose = currentPose;
        currentPose = animation->GetAnimator().GetPose();
    }
    if (grounded && speed > 0.5f) {
        stepDistance += speed * dt;
        if (stepDistance >= (speed > kWalkSpeed ? 1.6f : 1.15f)) {
            stepDistance = 0.0f;
            PlaySound("step");
        }
    }

    // Pressure plate: any dynamic prop resting on it unlocks the gate.
    if (!gateOpen) {
        Physics3D::Shape probe;
        probe.kind = Physics3D::Shape::Kind::Box;
        probe.halfExtents = {lv.layout.plateSize.x * 0.5f - 0.15f, 0.3f,
                             lv.layout.plateSize.z * 0.5f - 0.15f};
        const Vec3 centre = lv.layout.plate + Vec3{0, lv.layout.plateSize.y * 0.5f + 0.35f, 0};
        for (const Physics3D::BodyId body : lv.world.Overlap(probe, {centre, {}})) {
            const bool isProp = std::any_of(lv.props.begin(), lv.props.end(),
                                            [body](const Prop &prop) { return prop.body == body; });
            if (AdmitTrigger("yard.pressure-plate", !gateOpen, isProp)) {
                OpenGate(true);
                checkpoint = feet;
                checkpointYaw = yaw;
                SaveProgress();
                break;
            }
        }
    }

    // Lantern triggers.
    for (std::size_t i = 0; i < kLanternCount; ++i) {
        const Vec3 offset = feet - lv.layout.lanterns[i];
        if (AdmitTrigger(kLanternIds[i], !lit[i],
                         LengthXZ(offset) < kLanternRadius && std::fabs(offset.y) < 1.2f)) {
            LightLantern(i, true);
            checkpoint = feet;
            checkpointYaw = yaw;
            SaveProgress();
        }
    }

    // Exit trigger once every lantern burns.
    const bool exitOpen = std::all_of(lit.begin(), lit.end(), [](bool on) { return on; });
    const Vec3 toExit = feet - lv.layout.exit;
    if (AdmitTrigger("yard.exit", exitOpen && !stats.victory,
                     LengthXZ(toExit) < lv.layout.exitRadius && std::fabs(toExit.y) < 1.5f)) {
        stats.victory = true;
        stats.victoryTick = tick;
        victoryTicks = 0;
        PlaySound("victory");
        std::string error;
        Gameplay::SaveFile::Delete(SavePath(), error);
    }

    // Falling out of the yard returns to the last checkpoint.
    if (pose.position.y < kFallLimit) {
        ++stats.respawns;
        RespawnCharacter(checkpoint, checkpointYaw);
        toast = "BACK TO THE LAST LANTERN";
        toastTicks = 120;
    }
    if (toastTicks > 1) {
        --toastTicks;
    } else if (toastTicks == 1 && AdmitToastExpiry()) {
        toastTicks = 0;
        toast.clear();
    }

    // Listener follows the follow-camera (render-independent, so headless too).
    if (audio) {
        const Vec3 back{std::sin(cameraYaw), 0.0f, std::cos(cameraYaw)};
        audio->SetListener(feet + Vec3{0, 1.4f, 0} + back * 5.0f + Vec3{0, 2.9f, 0}, -back);
    }
}

void Game::Impl::HashTick() {
    hash.Mix(static_cast<std::uint64_t>(tick));
    const GameState *top = stack.GetTop();
    const std::string state = top != nullptr ? top->GetName() : "";
    for (const char c : state) {
        hash.Mix(static_cast<std::uint64_t>(static_cast<unsigned char>(c)));
    }
    if (!level || level->character == 0) {
        return;
    }
    const Level &lv = *level;
    hash.Mix(lv.world.GetCharacterPose(lv.character).position);
    hash.Mix(yaw);
    hash.Mix(cameraYaw);
    hash.Mix(static_cast<std::uint64_t>((lit[0] ? 1u : 0u) | (lit[1] ? 2u : 0u) |
                                        (lit[2] ? 4u : 0u) | (gateOpen ? 8u : 0u)));
    for (const Prop &prop : lv.props) {
        const Physics3D::Pose pose = lv.world.GetPose(prop.body);
        hash.Mix(pose.position);
        hash.Mix(pose.rotation.x);
        hash.Mix(pose.rotation.y);
        hash.Mix(pose.rotation.z);
        hash.Mix(pose.rotation.w);
    }
}

// ---------------------------------------------------------------------------
// Rendering helpers
// ---------------------------------------------------------------------------

void Game::Impl::CreateRenderResources() {
    if (!batch.Create(*device, 4096) || !text.Create() || !ui.Create()) {
        throw std::runtime_error("2D renderer initialization failed");
    }
    uiCamera.SetVirtualResolution(kViewWidth, kViewHeight);
    uiCamera.SetPosition({kViewWidth * 0.5f, kViewHeight * 0.5f});
    renderer = std::make_unique<Render3D::Renderer3D>(1280, 720);
    renderer->SetEnvironment(16, SkyRadiance(16));
    for (std::size_t i = 0; i < looks.size(); ++i) {
        looks[i] = std::make_unique<Render3D::Model>(LookData(static_cast<Look>(i)));
    }
    characterModel = std::make_unique<Render3D::Model>(characterData);
    settings.shadowResolution = 2048;
    settings.exposure = 0.75f;
    settings.bloomStrength = 0.05f;
    settings.shadowBias = 0.0012f;
    settings.shadowSlopeBias = 0.004f;
    settings.saturation = 1.1f;
    camera.farPlane = 90.0f;
    camera.nearPlane = 0.1f;
}

void Game::Impl::DestroyRenderResources() noexcept {
    characterModel.reset();
    for (auto &look : looks) {
        look.reset();
    }
    renderer.reset();
    ui.Destroy();
    text.Destroy();
    batch.Destroy();
}

Vec3 Game::Impl::PlayerFeet(float alpha) const {
    if (!level || level->character == 0) {
        return {};
    }
    return level->world.GetCharacterPose(level->character, alpha).position - Vec3{0, 0.9f, 0};
}

void Game::Impl::UpdateCamera(float alpha, bool title, int width, int height) {
    camera.aspect = static_cast<float>(width) / static_cast<float>(std::max(1, height));
    if (title || !level) {
        const float angle = static_cast<float>(renderClock * 0.08);
        camera.target = {0.0f, 1.0f, 0.0f};
        camera.position = {std::sin(angle) * 19.0f, 10.0f, std::cos(angle) * 19.0f};
        return;
    }
    const Vec3 target = PlayerFeet(alpha) + Vec3{0, 1.4f, 0};
    const float viewYaw = LerpAngle(previousCameraYaw, cameraYaw, alpha);
    const Vec3 back{std::sin(viewYaw), 0.0f, std::cos(viewYaw)};
    const Vec3 desired = target + back * 5.0f + Vec3{0, 2.9f, 0}; // clears 3 m walls
    // Keep the camera on the player's side of walls.
    const Vec3 start = target + back * 0.45f;
    const Physics3D::Hit hit = level->world.RayCast(start, desired - start);
    Vec3 position = desired;
    if (hit.body != 0 && !hit.character && hit.fraction < 1.0f) {
        position = start + (desired - start) * std::max(0.05f, hit.fraction - 0.08f);
    }
    camera.position = position;
    camera.target = target;
}

void Game::Impl::DrawWorld(int width, int height, bool title) {
    ENGINE_PROFILE_SCOPE("Lantern render 3D");
    if (renderer->GetWidth() != width || renderer->GetHeight() != height) {
        renderer->Resize(width, height);
    }
    UpdateCamera(renderAlpha, title, width, height);
    std::vector<Render3D::Instance> items;
    const auto add = [&items](const Render3D::Model &model, const Mat4 &transform,
                              const Animation::Pose *pose = nullptr) {
        const auto draws = model.Instances(transform, pose);
        items.insert(items.end(), draws.begin(), draws.end());
    };
    const auto look = [this](Look which) -> const Render3D::Model & {
        return *looks[static_cast<std::size_t>(which)];
    };
    Render3D::Lighting lighting;
    lighting.sun.direction = {-0.45f, -1.0f, -0.35f};
    lighting.sun.color = {1.0f, 0.93f, 0.82f};
    lighting.sun.intensity = 2.4f;
    lighting.ambientIntensity = 0.22f;
    if (level) {
        Level &lv = *level;
        for (const auto &[which, transform] : lv.staticDraws) {
            add(look(which), transform);
        }
        lv.world.SyncTransforms(lv.scene, lv.bindings, renderAlpha);
        for (const Prop &prop : lv.props) {
            add(look(prop.kind == Kind::Crate ? Look::Crate : Look::Barrel),
                lv.scene.GetWorldTransform(prop.entity));
        }
        const Physics3D::Pose gate = lv.world.Interpolate(lv.gate, renderAlpha);
        add(look(Look::Gate), TRS(gate.position, gate.rotation, lv.gateSize));
        add(look(gateOpen ? Look::PlateOn : Look::PlateOff),
            TRS(lv.layout.plate, {}, lv.layout.plateSize));
        for (std::size_t i = 0; i < kLanternCount; ++i) {
            const Vec3 lamp = lv.layout.lanterns[i] + Vec3{0, 1.25f, 0};
            add(look(lit[i] ? Look::LampOn : Look::LampOff), TRS(lamp, {}, {0.42f, 0.5f, 0.42f}));
            if (lit[i]) {
                lighting.points.push_back(
                    {lamp + Vec3{0, 0.4f, 0}, {1.0f, 0.72f, 0.38f}, 9.0f, 9.0f});
            }
        }
        const bool exitOpen = std::all_of(lit.begin(), lit.end(), [](bool on) { return on; });
        add(look(exitOpen ? Look::ExitOpen : Look::ExitClosed),
            TRS(lv.layout.exit + Vec3{0, 0.06f, 0}, {},
                {lv.layout.exitRadius * 2.0f, 0.12f, lv.layout.exitRadius * 2.0f}));
        if (exitOpen) {
            Render3D::SpotLight spot;
            spot.position = lv.layout.exit + Vec3{0, 5.0f, 0};
            spot.direction = {0, -1, 0};
            spot.color = {0.4f, 1.0f, 0.6f};
            spot.intensity = 40.0f;
            spot.range = 9.0f;
            lighting.spots.push_back(spot);
        }
        for (const Vec3 lamp : lv.layout.lamps) {
            lighting.points.push_back({lamp, {1.0f, 0.85f, 0.6f}, 4.0f, 8.0f});
        }
        if (lv.character != 0 && characterModel) {
            const float facing = LerpAngle(previousYaw, yaw, renderAlpha);
            const Animation::Pose pose =
                animation ? Animation::BlendPoses(characterData.rig, previousPose, currentPose,
                                                  renderAlpha)
                          : Animation::Pose{};
            add(*characterModel, TRS(PlayerFeet(renderAlpha), YawRotation(facing)),
                animation ? &pose : nullptr);
        }
    }
    const std::vector<DebugLine3D> debug =
        showColliders && level ? level->world.DebugDraw() : std::vector<DebugLine3D>{};
    lastStats = renderer->Render(camera, items, lighting, settings, debug);
    hasStats = true;
    renderer->Present(width, height);
}

void Game::Impl::DrawText(const std::string &message, Vec2 position, float scale,
                          Render::Color color) {
    text.Draw(batch, message, position + Vec2{1.0f, 1.0f}, {0, 0, 0, 0.7f * color.a}, scale, 2990);
    text.Draw(batch, message, position, color, scale, 3000);
}

void Game::Impl::DrawCentred(const std::string &message, float y, float scale,
                             Render::Color color) {
    const float width = static_cast<float>(message.size()) * 8.0f * scale;
    DrawText(message, {(kViewWidth - width) * 0.5f, y}, scale, color);
}

void Game::Impl::DrawCanvas(const UI::Canvas &canvas, int layer) {
    UI::Style style;
    ui.Draw(batch, text, canvas, style, layer);
}

void Game::Impl::DrawHud() {
    const int count = static_cast<int>(std::count(lit.begin(), lit.end(), true));
    DrawText("LANTERNS " + std::to_string(count) + "/3", {10, 10}, 1.0f, {1.0f, 0.82f, 0.45f, 1});
    std::string objective;
    if (count == static_cast<int>(kLanternCount)) {
        objective = "REACH THE GLOWING EXIT";
    } else if (!gateOpen && !lit[2]) {
        objective = lit[0] && lit[1] ? "PUSH THE CRATE ONTO THE PLATE" : "LIGHT THE LANTERNS";
    } else {
        objective = "LIGHT THE LANTERNS";
    }
    DrawText(objective, {10, 22}, 1.0f, {0.85f, 0.9f, 1.0f, 1});
    const int seconds = playTicks / 60;
    std::ostringstream clock;
    clock << std::setw(2) << std::setfill('0') << seconds / 60 << ':' << std::setw(2)
          << std::setfill('0') << seconds % 60;
    DrawText(clock.str(), {kViewWidth - 50.0f, 10}, 1.0f);
    DrawText("WASD MOVE  SHIFT RUN  SPACE JUMP  Q/E TURN  ESC PAUSE", {10, kViewHeight - 16}, 1.0f,
             {1, 1, 1, 0.7f});
    if (!toast.empty()) {
        DrawCentred(toast, 70.0f, 1.0f,
                    {1.0f, 0.95f, 0.7f, std::min(1.0f, static_cast<float>(toastTicks) / 30.0f)});
    }
}

// ---------------------------------------------------------------------------
// States
// ---------------------------------------------------------------------------

namespace {

std::unique_ptr<GameState> MakeTitle(Game::Impl &game);
std::unique_ptr<GameState> MakePlay(Game::Impl &game, bool resume);
std::unique_ptr<GameState> MakeVictory(Game::Impl &game);

UI::WidgetId AddButton(UI::Canvas &canvas, float y, const std::string &label) {
    return canvas.AddButton({kViewWidth * 0.5f - 70.0f, y, 140.0f, 18.0f}, label);
}

class TitleState final : public GameState {
  public:
    explicit TitleState(Game::Impl &game) : m_Game(game) {
        m_Canvas.AddPanel({kViewWidth * 0.5f - 90.0f, 120.0f, 180.0f, 96.0f});
        m_Continue = AddButton(m_Canvas, 132.0f, "CONTINUE");
        m_New = AddButton(m_Canvas, 156.0f, "NEW GAME");
        m_Quit = AddButton(m_Canvas, 180.0f, "QUIT");
        const bool canContinue = game.HasContinue();
        m_Canvas.SetEnabled(m_Continue, canContinue);
        m_Canvas.SetFocus(canContinue ? m_Continue : m_New);
    }
    const char *GetName() const noexcept override { return "title"; }
    void OnEnter(GameStateStack &) override {
        if (!m_Game.level) {
            m_Game.StartRun(nullptr); // backdrop
        }
        m_Game.StartWind();
    }
    void FixedUpdate(GameStateStack &stack, float) override {
        const UI::UpdateResult result = m_Canvas.Update(m_Game.Navigation());
        if (result.focusChanged) {
            m_Game.PlaySound("menu");
        }
        if (result.activated == m_Continue) {
            m_Game.PlaySound("menu");
            stack.Replace(MakePlay(m_Game, true));
        } else if (result.activated == m_New) {
            m_Game.PlaySound("menu");
            std::string error;
            Gameplay::SaveFile::Delete(m_Game.SavePath(), error);
            stack.Replace(MakePlay(m_Game, false));
        } else if (result.activated == m_Quit || result.cancelled) {
            m_Game.quit = true;
        }
    }
    void Render(GameStateStack &) override {
        m_Game.DrawCentred("LANTERN YARD", 52.0f, 3.0f, {1.0f, 0.8f, 0.4f, 1});
        m_Game.DrawCentred("A GAMEENGINE 3D VERTICAL SLICE", 84.0f, 1.0f, {0.9f, 0.95f, 1, 1});
        m_Game.DrawCanvas(m_Canvas, 2000);
    }

  private:
    Game::Impl &m_Game;
    UI::Canvas m_Canvas;
    UI::WidgetId m_Continue = 0, m_New = 0, m_Quit = 0;
};

class PauseState final : public GameState {
  public:
    explicit PauseState(Game::Impl &game) : m_Game(game) {
        m_Canvas.AddPanel({kViewWidth * 0.5f - 90.0f, 90.0f, 180.0f, 100.0f});
        m_Canvas.AddLabel({kViewWidth * 0.5f - 90.0f, 98.0f, 180.0f, 12.0f}, "PAUSED",
                          UI::TextAlign::Center);
        m_Resume = AddButton(m_Canvas, 116.0f, "RESUME");
        m_Save = AddButton(m_Canvas, 140.0f, "SAVE AND QUIT");
        m_Quit = AddButton(m_Canvas, 164.0f, "QUIT GAME");
        m_Canvas.SetFocus(m_Resume);
    }
    const char *GetName() const noexcept override { return "pause"; }
    bool IsOverlay() const noexcept override { return true; }
    void FixedUpdate(GameStateStack &stack, float) override {
        if (m_Game.input.WasPressed(Pause)) {
            stack.Pop();
            return;
        }
        const UI::UpdateResult result = m_Canvas.Update(m_Game.Navigation());
        if (result.focusChanged) {
            m_Game.PlaySound("menu");
        }
        if (result.cancelled || result.activated == m_Resume) {
            stack.Pop();
        } else if (result.activated == m_Save) {
            m_Game.checkpoint = m_Game.PlayerFeet(1.0f);
            m_Game.checkpointYaw = m_Game.yaw;
            m_Game.SaveProgress();
            m_Game.UnloadLevel();
            stack.Clear();
            stack.Push(MakeTitle(m_Game));
        } else if (result.activated == m_Quit) {
            m_Game.quit = true;
        }
    }
    void Render(GameStateStack &) override { m_Game.DrawCanvas(m_Canvas, 2500); }

  private:
    Game::Impl &m_Game;
    UI::Canvas m_Canvas;
    UI::WidgetId m_Resume = 0, m_Save = 0, m_Quit = 0;
};

class PlayState final : public GameState {
  public:
    PlayState(Game::Impl &game, bool resume) : m_Game(game), m_Resume(resume) {}
    const char *GetName() const noexcept override { return "play"; }
    void OnEnter(GameStateStack &) override {
        Gameplay::SaveData data;
        const bool loaded = m_Resume && Gameplay::SaveFile::Read(m_Game.SavePath(), data).Ok() &&
                            data.GetInt("schema", 0) == kSaveSchema;
        m_Game.StartRun(loaded ? &data : nullptr);
        m_Game.StartWind();
    }
    void FixedUpdate(GameStateStack &stack, float dt) override {
        if (m_Game.input.WasPressed(Pause)) {
            stack.Push(std::make_unique<PauseState>(m_Game));
            return;
        }
        m_Game.SimulatePlay(dt);
        if (m_Game.stats.victory) {
            stack.Replace(MakeVictory(m_Game));
        }
    }
    void Render(GameStateStack &) override { m_Game.DrawHud(); }

  private:
    Game::Impl &m_Game;
    bool m_Resume;
};

class VictoryState final : public GameState {
  public:
    explicit VictoryState(Game::Impl &game) : m_Game(game) {
        m_Canvas.AddPanel({kViewWidth * 0.5f - 110.0f, 70.0f, 220.0f, 120.0f});
        m_Title = AddButton(m_Canvas, 160.0f, "BACK TO TITLE");
        m_Canvas.SetFocus(m_Title);
    }
    const char *GetName() const noexcept override { return "victory"; }
    void FixedUpdate(GameStateStack &stack, float) override {
        const UI::UpdateResult result = m_Canvas.Update(m_Game.Navigation());
        if (result.activated == m_Title) {
            m_Game.UnloadLevel();
            stack.Replace(MakeTitle(m_Game));
        }
    }
    void Render(GameStateStack &) override {
        m_Game.DrawCanvas(m_Canvas, 2000);
        m_Game.DrawCentred("THE YARD IS LIT", 82.0f, 2.0f, {1.0f, 0.85f, 0.45f, 1});
        const int seconds = m_Game.playTicks / 60;
        m_Game.DrawCentred("TIME " + std::to_string(seconds / 60) + "M " +
                               std::to_string(seconds % 60) + "S   JUMPS " +
                               std::to_string(m_Game.stats.jumps),
                           112.0f);
        m_Game.DrawCentred("THANK YOU FOR PLAYING", 132.0f, 1.0f, {0.85f, 0.9f, 1, 1});
    }

  private:
    Game::Impl &m_Game;
    UI::Canvas m_Canvas;
    UI::WidgetId m_Title = 0;
};

std::unique_ptr<GameState> MakeTitle(Game::Impl &game) {
    return std::make_unique<TitleState>(game);
}
std::unique_ptr<GameState> MakePlay(Game::Impl &game, bool resume) {
    return std::make_unique<PlayState>(game, resume);
}
std::unique_ptr<GameState> MakeVictory(Game::Impl &game) {
    return std::make_unique<VictoryState>(game);
}

} // namespace

// ---------------------------------------------------------------------------
// Game
// ---------------------------------------------------------------------------

Game::Game(GameOptions options) : m_Impl(std::make_unique<Impl>(std::move(options))) {
    Impl &game = *m_Impl;
    game.saveDirectory = game.options.saveDirectory.empty()
                             ? Gameplay::DefaultSaveDirectory("LanternYard")
                             : game.options.saveDirectory;
    game.DefineActions();
}

Game::~Game() { Shutdown(); }

void Game::Initialize(Window &window) {
    Impl &game = *m_Impl;
    if (game.initialized) {
        throw std::logic_error("Game::Initialize called twice");
    }
    game.initialized = true;
    if (game.options.render && window.HasOpenGLContext()) {
        game.ownedDevice = std::make_unique<Render::RenderDevice>(window);
        if (!game.ownedDevice->IsValid()) {
            throw std::runtime_error("render device initialization failed");
        }
        game.device = game.ownedDevice.get();
    }
    game.assets = std::make_unique<Assets::AssetManager>(
        game.device, game.options.assetRoot.empty() ? Assets::AssetManager::ResolveRoot()
                                                    : game.options.assetRoot);
    game.levelSource = game.assets->Load<Assets::TextAsset>(kLevelPath);
    const Assets::TextAsset *source = game.assets->Get(game.levelSource);
    if (source == nullptr || source->IsPlaceholder()) {
        throw std::runtime_error(std::string("missing level ") + kLevelPath);
    }
    std::string error;
    if (!Render3D::GltfLoader::Load(*game.assets, kModelPath, game.characterData, error)) {
        throw std::runtime_error(std::string("character model ") + kModelPath + ": " + error);
    }
    if (game.characterData.clips.size() < 3) {
        throw std::runtime_error("character model needs idle, walk and run clips");
    }
    if (game.Rendering()) {
        game.CreateRenderResources();
    }
    game.LoadSounds();
    if (!game.options.nullAudio) {
        try {
            game.audio = std::make_unique<Audio::AudioSystem>(false);
            game.audioIsNull = false;
        } catch (const std::exception &exception) {
            Log::Warning("[lantern] no audio device (", exception.what(),
                         "); using the null mixer");
        }
    }
    if (!game.audio) {
        game.audio = std::make_unique<Audio::AudioSystem>(true);
        game.audioIsNull = true;
    }
    game.audio->SetVolume(Audio::Bus::Master, 0.7f);
    game.audio->SetVolume(Audio::Bus::Music, 0.35f);
    game.audio->SetVolume(Audio::Bus::SFX, 0.85f);
    game.stack.Push(MakeTitle(game));
    game.stack.ApplyPending();
}

void Game::ProcessInput(InputSystem &input) {
    Impl &game = *m_Impl;
    if (game.options.replay == nullptr) {
        game.latch.Push(game.actions.Update(input));
    }
}

void Game::FixedUpdate(float deltaTime) {
    Impl &game = *m_Impl;
    if (!game.initialized || game.shutdown || game.quit) {
        return;
    }
    if (game.options.replay != nullptr) {
        if (!game.options.replay->GetFrame(static_cast<std::size_t>(game.tick), game.input)) {
            game.input.Clear();
        }
    } else {
        game.input = game.latch.Consume();
    }
    if (game.options.record) {
        game.recording.Append(game.input);
    }
    game.stack.FixedUpdate(deltaTime);
    if (game.stack.IsEmpty()) {
        game.stack.Push(MakeTitle(game));
        game.stack.ApplyPending();
    }
    if (game.audioIsNull) {
        game.audio->Mix(800); // 1/60 s at 48 kHz so null-mixer voices finish
    }
    game.audio->CollectFinished();
    game.HashTick();
    ++game.tick;

    if (game.victoryTicks >= 0) {
        ++game.victoryTicks;
        if (game.options.exitAfterVictoryTicks >= 0 &&
            game.victoryTicks >= game.options.exitAfterVictoryTicks) {
            if (game.options.loopReplay && game.options.replay != nullptr) {
                const int restarts = game.stats.restarts + 1;
                game.lastRunHash = game.hash.value;
                game.stack.Clear();
                game.UnloadLevel();
                game.stack.Push(MakeTitle(game));
                game.stack.ApplyPending();
                game.stats = GameStats{};
                game.stats.restarts = restarts;
                game.victoryTicks = -1;
                game.tick = 0;
                game.hash = Hasher{};
            } else {
                game.quit = true;
            }
        }
    }
}

void Game::Update(float) {}

void Game::Render(std::size_t framebufferWidth, std::size_t framebufferHeight, float alpha) {
    Impl &game = *m_Impl;
    if (!game.Rendering() || game.shutdown || framebufferWidth == 0 || framebufferHeight == 0) {
        return;
    }
    const int width = static_cast<int>(framebufferWidth);
    const int height = static_cast<int>(framebufferHeight);
    game.renderAlpha = std::clamp(alpha, 0.0f, 1.0f);
    game.renderClock += 1.0 / 60.0;
    const GameState *top = game.stack.GetTop();
    const bool title = top == nullptr || std::string(top->GetName()) == "title";
    game.DrawWorld(width, height, title);
    game.device->SetViewport(0, 0, width, height);
    game.uiCamera.SetWindowSize(width, height);
    game.batch.Begin(game.uiCamera);
    game.stack.Render();
    game.batch.End();
}

void Game::OnWindowEvent(const WindowEvent &event) {
    Impl &game = *m_Impl;
    if (event.type != WindowEventType::FocusLost && event.type != WindowEventType::FocusGained) {
        return;
    }
    const bool focused = event.type == WindowEventType::FocusGained;
    if (game.audio) {
        game.audio->SetFocused(focused);
    }
    if (!focused) {
        game.actions.Reset();
        game.latch.Reset();
    }
    const GameState *top = game.stack.GetTop();
    if (!focused && game.options.pauseOnFocusLoss && game.options.replay == nullptr &&
        top != nullptr && std::string(top->GetName()) == "play") {
        game.stack.Push(std::make_unique<PauseState>(game));
        game.stack.ApplyPending();
    }
}

ResourceReport Game::Shutdown() {
    Impl &game = *m_Impl;
    ResourceReport report;
    if (game.shutdown) {
        return report;
    }
    game.shutdown = true;
    game.stack.Clear();
    game.stack.ApplyPending();
    game.UnloadLevel();
    game.animation.reset();
    game.definition.Clear();
    if (game.audio) {
        game.audio->Shutdown();
        report.liveVoices = game.audio->GetLiveVoiceCount();
        game.audio.reset();
    }
    if (game.assets) {
        for (auto &sound : game.sounds) {
            game.assets->Release(sound.second);
        }
        game.sounds.clear();
        game.assets->Release(game.levelSource);
        report.liveAssets = game.assets->GetLiveAssetCount();
        game.assets->Shutdown();
        game.assets.reset();
    }
    game.DestroyRenderResources();
    game.ownedDevice.reset();
    game.device = nullptr;
    report.liveRenderResources = Render::RenderDevice::GetLiveResourceCount();
    return report;
}

bool Game::WantsQuit() const noexcept { return m_Impl->quit; }
void Game::RequestQuit() noexcept { m_Impl->quit = true; }

std::string Game::GetStateName() const {
    const GameState *top = m_Impl->stack.GetTop();
    return top != nullptr ? top->GetName() : "";
}

PlayerView Game::GetPlayer() const {
    PlayerView view;
    const Impl &game = *m_Impl;
    if (!game.level || game.level->character == 0) {
        return view;
    }
    view.present = true;
    view.position = game.PlayerFeet(1.0f);
    view.yaw = game.yaw;
    view.grounded = game.grounded;
    view.speed = game.speed;
    view.animation = game.animation ? game.animation->GetState() : "";
    return view;
}

std::array<bool, kLanternCount> Game::GetLanterns() const { return m_Impl->lit; }
Vec3 Game::GetLanternPosition(std::size_t index) const {
    return m_Impl->level && index < kLanternCount ? m_Impl->level->layout.lanterns[index] : Vec3{};
}
Vec3 Game::GetExitPosition() const { return m_Impl->level ? m_Impl->level->layout.exit : Vec3{}; }
bool Game::IsGateOpen() const noexcept { return m_Impl->gateOpen; }
bool Game::IsExitOpen() const noexcept {
    return std::all_of(m_Impl->lit.begin(), m_Impl->lit.end(), [](bool on) { return on; });
}
Vec3 Game::GetPuzzleCratePosition() const {
    const Impl &game = *m_Impl;
    if (!game.level || game.level->props.empty()) {
        return {};
    }
    return game.level->world.GetPose(game.level->props[game.level->puzzleCrate].body).position;
}
Vec3 Game::GetPlatePosition() const { return m_Impl->level ? m_Impl->level->layout.plate : Vec3{}; }
std::size_t Game::GetPropCount() const noexcept {
    return m_Impl->level ? m_Impl->level->props.size() : 0;
}
float Game::GetCameraYaw() const noexcept { return m_Impl->cameraYaw; }
const GameStats &Game::GetStats() const noexcept { return m_Impl->stats; }
std::uint64_t Game::GetTick() const noexcept { return m_Impl->tick; }
std::uint64_t Game::GetHash() const noexcept { return m_Impl->hash.value; }
std::uint64_t Game::GetLastRunHash() const noexcept { return m_Impl->lastRunHash; }
const ActionFrame &Game::GetLastTickInput() const noexcept { return m_Impl->input; }
const ActionRecording &Game::GetRecording() const noexcept { return m_Impl->recording; }
ActionMap &Game::GetActions() noexcept { return m_Impl->actions; }
std::filesystem::path Game::GetSavePath() const { return m_Impl->SavePath(); }

ResourceReport Game::GetResources() const {
    ResourceReport report;
    const Impl &game = *m_Impl;
    report.liveAssets = game.assets ? game.assets->GetLiveAssetCount() : 0;
    report.liveVoices = game.audio ? game.audio->GetLiveVoiceCount() : 0;
    report.liveEntities = game.level ? game.level->scene.GetEntityCount() : 0;
    report.liveBodies = game.level ? game.level->world.GetBodyCount() : 0;
    report.liveRenderResources = Render::RenderDevice::GetLiveResourceCount();
    return report;
}

const Render3D::FrameStatistics *Game::GetRenderStatistics() const noexcept {
    return m_Impl->hasStats ? &m_Impl->lastStats : nullptr;
}

bool Game::ReadFramebuffer(int width, int height, std::vector<unsigned char> &rgba) const {
    return m_Impl->device != nullptr && m_Impl->device->ReadPixels(0, 0, width, height, rgba);
}

Render::RenderDevice *Game::GetDevice() noexcept { return m_Impl->device; }
Assets::AssetManager *Game::GetAssets() noexcept { return m_Impl->assets.get(); }
Scene::Scene *Game::GetLevelDefinition() noexcept { return &m_Impl->definition; }
Assets::AssetHandle<Assets::TextAsset> Game::GetLevelSource() const { return m_Impl->levelSource; }

bool Game::ReloadLevel(const std::string &json, std::string &error) {
    Impl &game = *m_Impl;
    LevelLayout layout;
    if (!game.LoadDefinition(json, layout, error)) {
        return false;
    }
    if (!game.level) {
        return true; // applied on the next StartRun
    }
    // Keep progress: lit lanterns, gate and the player's position.
    const auto litBefore = game.lit;
    const bool gateBefore = game.gateOpen;
    const Vec3 feet = game.PlayerFeet(1.0f);
    const float facing = game.yaw;
    game.BuildLevel(std::move(layout));
    game.lit = {};
    game.gateOpen = false;
    if (gateBefore) {
        game.OpenGate(false);
        game.gateAmount = 1.0f;
        game.level->world.Teleport(game.level->gate,
                                   {game.level->gateClosed - Vec3{0, kGateDrop, 0}, {}});
    }
    for (std::size_t i = 0; i < kLanternCount; ++i) {
        if (litBefore[i]) {
            game.LightLantern(i, false);
        }
    }
    game.RespawnCharacter(feet, facing);
    Log::Info("[lantern] level reloaded: ", game.level->layout.pieces.size(), " pieces");
    return true;
}

bool Game::SaveLevelDefinition(std::string &error) {
    Impl &game = *m_Impl;
    std::string json;
    if (!Scene::SceneSerializer::Save(game.definition, json, error)) {
        return false;
    }
    LevelLayout layout;
    if (!ParseLevel(game.definition, layout, error)) {
        return false; // never write a level the game cannot load
    }
    const std::filesystem::path path = game.assets->GetSourceFile(game.levelSource);
    if (path.empty()) {
        error = "level source file is unknown";
        return false;
    }
    return Gameplay::WriteFileAtomic(path, json, error);
}

void Game::SetShowColliders(bool show) noexcept { m_Impl->showColliders = show; }

std::string HashToHex(std::uint64_t hash) {
    std::ostringstream out;
    out << std::hex << std::setw(16) << std::setfill('0') << hash;
    return out.str();
}

} // namespace Lantern
