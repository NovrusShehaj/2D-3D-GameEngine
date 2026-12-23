// PlatformerGame.cpp
// P13: Lumen Leap gameplay, states, content loading, saving, and rendering.
#include "PlatformerGame.hpp"

#include "Engine/Animation/SpriteAnimation.hpp"
#include "Engine/Assets/AssetManager.hpp"
#include "Engine/Audio/AudioSystem.hpp"
#include "Engine/Core/Log.hpp"
#include "Engine/Gameplay/CameraFollow.hpp"
#include "Engine/Gameplay/CharacterController.hpp"
#include "Engine/Gameplay/GameStateStack.hpp"
#include "Engine/Gameplay/SaveGame.hpp"
#include "Engine/Input/InputSystem.hpp"
#include "Engine/Physics2D/World.hpp"
#include "Engine/Platform/Window.hpp"
#include "Engine/Render/RenderDevice.hpp"
#include "Engine/Render2D/Camera2D.hpp"
#include "Engine/Render2D/DebugDraw.hpp"
#include "Engine/Render2D/ParticleEmitter.hpp"
#include "Engine/Render2D/SpriteBatch.hpp"
#include "Engine/Render2D/TextRenderer.hpp"
#include "Engine/Render2D/TiledMap.hpp"
#include "Engine/Render2D/Tilemap.hpp"
#include "Engine/Scene/Scene.hpp"
#include "Engine/UI/Canvas.hpp"
#include "Engine/UI/UIRenderer.hpp"

#include <algorithm>
#include <array>
#include <cctype>
#include <cmath>
#include <cstdio>
#include <cstring>
#include <map>
#include <stdexcept>
#include <utility>

namespace Platformer {

using namespace Engine;
using Engine::Gameplay::GameState;
using Engine::Gameplay::GameStateStack;

namespace {

constexpr float kViewWidth = 320.0f;
constexpr float kViewHeight = 180.0f;
constexpr float kTile = 16.0f;
constexpr Vec2 kPlayerSize{10.0f, 14.0f};
constexpr int kDeathTicks = 45;
constexpr int kLevelClearTicks = 150;
constexpr float kStompBounce = 240.0f;
constexpr std::int64_t kSaveSchema = 1;

constexpr std::uint32_t kLayerWorld = 1u;
constexpr std::uint32_t kLayerPlayer = 2u;
constexpr std::uint32_t kLayerEnemy = 4u;
constexpr std::uint32_t kLayerPickup = 8u;

const char *const kSpriteSheet = "platformer/sprites.png";
const char *const kLevelPaths[Game::kLevelCount] = {"platformer/levels/level1.json",
                                                    "platformer/levels/level2.json"};
const char *const kLevelTitles[Game::kLevelCount] = {"MEADOW PATH", "BRICK HEIGHTS"};

const Render::Color kSky{0.38f, 0.64f, 0.88f, 1.0f};
const Render::Color kNight{0.06f, 0.07f, 0.14f, 1.0f};
const Render::Color kWhite{1.0f, 1.0f, 1.0f, 1.0f};
const Render::Color kGold{1.0f, 0.82f, 0.30f, 1.0f};

Rect Cell(int column, int row, int width = 1, int height = 1) {
    return {static_cast<float>(column) * kTile, static_cast<float>(row) * kTile,
            static_cast<float>(width) * kTile, static_cast<float>(height) * kTile};
}

const Rect kParticleTexel{126.0f, 62.0f, 2.0f, 2.0f};

Animation::AnimationClip Clip(const char *name, std::vector<Rect> cells, float duration,
                              bool loop) {
    Animation::AnimationClip clip;
    clip.name = name;
    clip.loop = loop;
    for (const Rect &cell : cells) {
        clip.frames.push_back({cell, duration});
    }
    return clip;
}

bool Intersects(const Rect &a, const Rect &b) noexcept {
    return a.x < b.Right() && a.Right() > b.x && a.y < b.Bottom() && a.Bottom() > b.y;
}

Vec2 Lerp(Vec2 a, Vec2 b, float t) noexcept { return a + (b - a) * t; }

struct Hasher {
    std::uint64_t value = 14695981039346656037ull;
    void Bytes(const void *data, std::size_t size) noexcept {
        const auto *bytes = static_cast<const unsigned char *>(data);
        for (std::size_t i = 0; i < size; ++i) {
            value ^= bytes[i];
            value *= 1099511628211ull;
        }
    }
    void Float(float number) noexcept {
        std::uint32_t bits = 0;
        std::memcpy(&bits, &number, sizeof(bits));
        Bytes(&bits, sizeof(bits));
    }
    void Int(std::int64_t number) noexcept { Bytes(&number, sizeof(number)); }
};

std::string TimeText(std::uint64_t ticks) {
    const std::uint64_t seconds = ticks / 60u;
    char buffer[16];
    std::snprintf(buffer, sizeof(buffer), "%02u:%02u", static_cast<unsigned>(seconds / 60u),
                  static_cast<unsigned>(seconds % 60u));
    return buffer;
}

} // namespace

std::string HashToHex(std::uint64_t hash) {
    char buffer[17];
    std::snprintf(buffer, sizeof(buffer), "%016llx", static_cast<unsigned long long>(hash));
    return buffer;
}

// ---------------------------------------------------------------------------
// Level: one loaded Tiled map with its world, scene, and gameplay objects.
// ---------------------------------------------------------------------------

struct Coin {
    Scene::Entity entity;
    Physics2D::BodyId body = 0;
    bool collected = false;
};

struct Enemy {
    Scene::Entity entity;
    Physics2D::BodyId body = 0;
    std::unique_ptr<Engine::Gameplay::CharacterController> controller;
    float direction = -1.0f;
    bool alive = true;
    int squashTicks = 0;
    Vec2 previous;
    Animation::SpriteAnimator animator;
};

struct Marker {
    enum class Kind { Checkpoint, Goal, Hazard } kind = Kind::Hazard;
    Scene::Entity entity;
    Physics2D::BodyId body = 0;
    std::string id;
    Rect bounds;
    bool lit = false;
};

struct Level {
    int index = 0;
    Render2D::TiledMap map;
    Physics2D::World world{64.0f};
    Scene::Scene scene;
    Rect bounds;
    Vec2 spawn;
    std::vector<Coin> coins;
    std::vector<Enemy> enemies;
    std::vector<Marker> markers;
    std::map<Physics2D::BodyId, std::size_t> coinByBody;
    std::map<Physics2D::BodyId, std::size_t> markerByBody;

    Physics2D::BodyId player = 0;
    std::unique_ptr<Engine::Gameplay::CharacterController> controller;
    Scene::Entity playerEntity;
    Vec2 playerPrevious;
    float playerPreviousBottom = 0.0f;
    bool facingLeft = false;
    int deathTicks = 0; // > 0 while the death animation runs
    Engine::Gameplay::CheckpointTracker checkpoints;
    Animation::AnimationStateMachine animation;
    int coinsCollected = 0;
    int levelTicks = 0;
    bool complete = false;

    Engine::Gameplay::CameraFollow camera;
    Vec2 cameraPrevious;

    struct Layer {
        Render2D::Tilemap tilemap;
        std::unique_ptr<Render2D::TilemapRenderer> renderer;
    };
    std::vector<Layer> layers;
    Assets::AssetHandle<Assets::TextureAsset> tileset;
    bool hasTileset = false;

    Rect PlayerBounds() const {
        const Physics2D::Collider *collider = world.Get(player);
        return collider != nullptr ? collider->bounds : Rect();
    }
    std::string CoinMask() const {
        std::string mask;
        for (const Coin &coin : coins) {
            mask += coin.collected ? '1' : '0';
        }
        return mask;
    }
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
    bool focusPausePending = false; // ENG-P1-008: pause on the next tick, via the input
    bool quit = false;
    bool initialized = false;
    bool shutdown = false;

    std::unique_ptr<Assets::AssetManager> assets;
    std::unique_ptr<Audio::AudioSystem> audio;
    bool audioIsNull = true;
    std::map<std::string, Assets::AssetHandle<Assets::AudioAsset>> sounds;
    Audio::VoiceId music = 0;

    Render::RenderDevice *device = nullptr;
    std::unique_ptr<Render::RenderDevice> ownedDevice;
    Render2D::SpriteBatch batch;
    Render2D::TextRenderer text;
    UI::UIRenderer ui;
    Render2D::Camera2D worldCamera;
    Render2D::Camera2D backdropCamera;
    Render2D::Camera2D uiCamera;
    Assets::AssetHandle<Assets::TextureAsset> sprites;
    bool hasSprites = false;
    Render2D::DebugDraw debugDraw; // created on first use (developer tools)
    bool showColliders = false;

    std::unique_ptr<Level> level;
    std::vector<std::unique_ptr<Render2D::ParticleEmitter>> particles;
    std::uint32_t particleSeed = 1;

    // Pending gameplay requests raised by overlay states.
    bool restartFromCheckpoint = false;
    float renderAlpha = 0.0f;

    bool Rendering() const noexcept { return device != nullptr; }

    // --- Content ----------------------------------------------------------
    void DefineActions();
    void ApplyDefaultBindings();
    void LoadBindings();
    bool SaveBindings();
    void LoadSounds();
    void PlaySound(const char *name);
    void StartMusic();

    // --- Saving -----------------------------------------------------------
    std::filesystem::path SavePath() const { return saveDirectory / "slot0.save"; }
    std::filesystem::path BindingsPath() const { return saveDirectory / "bindings.json"; }
    bool HasContinue() const;
    void SaveProgress(int levelIndex, bool keepCheckpoint);

    // --- Levels -----------------------------------------------------------
    void LoadLevel(int index, const Engine::Gameplay::SaveData *resume);
    // ENG-P1-009: coins a level contains, read from its map (the level manifest).
    int CountLevelCoins(int index);
    void UnloadLevel();
    void SpawnPlayer(Vec2 position);
    void StepLevel(float dt);
    void KillPlayer();
    void Respawn();
    void CollectCoin(std::size_t index);
    void ActivateMarker(std::size_t index);
    void Burst(Vec2 at, Render::Color color, std::size_t count, float speed);
    void UpdateEntityVisuals();
    void HashTick();

    // --- Rendering --------------------------------------------------------
    void DrawLevel(float alpha);
    void DrawTexture(const Rect &source, const Rect &destination, bool flip, int layer,
                     Render::Color tint = kWhite);
    const Render::Texture2D *SpriteTexture() const;
    void BeginUi();
    void EndUi();
    void DrawCentredText(const std::string &message, float y, float scale, Render::Color color);
    void DrawCanvas(const UI::Canvas &canvas, int layer, bool opaque = false);
    void DrawBackdrop(Vec2 centre);

    // --- Navigation helper ------------------------------------------------
    UI::NavigationInput Navigation() const {
        UI::NavigationInput navigation;
        navigation.up = input.WasPressed(UiUp);
        navigation.down = input.WasPressed(UiDown);
        navigation.confirm = input.WasPressed(UiConfirm);
        navigation.cancel = input.WasPressed(UiBack);
        return navigation;
    }
};

// ---------------------------------------------------------------------------
// Actions and bindings
// ---------------------------------------------------------------------------

void Game::Impl::DefineActions() {
    const ActionId ids[] = {
        actions.AddAction("move", ActionType::Axis, 0.25f),
        actions.AddAction("jump", ActionType::Button),
        actions.AddAction("down", ActionType::Button, 0.5f),
        actions.AddAction("pause", ActionType::Button),
        actions.AddAction("ui_up", ActionType::Button, 0.5f),
        actions.AddAction("ui_down", ActionType::Button, 0.5f),
        actions.AddAction("ui_confirm", ActionType::Button),
        actions.AddAction("ui_back", ActionType::Button),
    };
    for (std::size_t i = 0; i < ActionCount; ++i) {
        if (ids[i] != static_cast<ActionId>(i)) {
            throw std::logic_error("platformer action ids out of order");
        }
    }
    ApplyDefaultBindings();
}

void Game::Impl::ApplyDefaultBindings() {
    using B = InputBinding;
    actions.SetBindings(Move, {B::FromKey(Key::Left, -1.0f), B::FromKey(Key::Right, 1.0f),
                               B::FromKey(Key::A, -1.0f), B::FromKey(Key::D, 1.0f),
                               B::FromGamepadButton(GamepadButton::DpadLeft, -1.0f),
                               B::FromGamepadButton(GamepadButton::DpadRight, 1.0f),
                               B::FromGamepadAxis(GamepadAxis::LeftX, 1.0f)});
    actions.SetBindings(Jump, {B::FromKey(Key::Space), B::FromKey(Key::Z), B::FromKey(Key::Up),
                               B::FromGamepadButton(GamepadButton::A)});
    actions.SetBindings(Down, {B::FromKey(Key::Down), B::FromKey(Key::S),
                               B::FromGamepadButton(GamepadButton::DpadDown),
                               B::FromGamepadAxis(GamepadAxis::LeftY, 1.0f)});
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

void Game::Impl::LoadBindings() {
    std::error_code code;
    if (!std::filesystem::exists(BindingsPath(), code)) {
        return;
    }
    std::string contents;
    std::string error;
    if (!Engine::Gameplay::ReadFile(BindingsPath(), contents, error) ||
        !actions.LoadBindings(contents, error)) {
        Log::Warning("[platformer] ignoring ", BindingsPath().u8string(), ": ", error);
        ApplyDefaultBindings();
    }
}

bool Game::Impl::SaveBindings() {
    std::string error;
    if (!Engine::Gameplay::WriteFileAtomic(BindingsPath(), actions.SaveBindings(), error)) {
        Log::Error("[platformer] could not save bindings: ", error);
        return false;
    }
    return true;
}

// ---------------------------------------------------------------------------
// Audio
// ---------------------------------------------------------------------------

void Game::Impl::LoadSounds() {
    for (const char *name : {"jump", "coin", "stomp", "hurt", "checkpoint", "goal", "menu"}) {
        sounds[name] =
            assets->Load<Assets::AudioAsset>(std::string("platformer/sfx/") + name + ".wav");
        const Assets::AudioAsset *asset = assets->Get(sounds[name]);
        if (asset == nullptr || asset->IsPlaceholder()) {
            throw std::runtime_error(std::string("missing sound effect: ") + name);
        }
    }
    sounds["music"] = assets->Load<Assets::AudioAsset>("platformer/music.ogg");
    const Assets::AudioAsset *track = assets->Get(sounds["music"]);
    if (track == nullptr || track->IsPlaceholder()) {
        throw std::runtime_error("missing music: platformer/music.ogg");
    }
}

void Game::Impl::PlaySound(const char *name) {
    if (!audio) {
        return;
    }
    const auto found = sounds.find(name);
    if (found == sounds.end()) {
        return;
    }
    if (const Assets::AudioAsset *asset = assets->Get(found->second)) {
        audio->Play(*asset, Audio::Bus::SFX);
    }
}

void Game::Impl::StartMusic() {
    if (!audio || (music != 0 && audio->IsPlaying(music))) {
        return;
    }
    if (const Assets::AudioAsset *asset = assets->Get(sounds["music"])) {
        music = audio->Play(*asset, Audio::Bus::Music, true);
    }
}

// ---------------------------------------------------------------------------
// Saving
// ---------------------------------------------------------------------------

bool Game::Impl::HasContinue() const {
    Engine::Gameplay::SaveData data;
    const auto result = Engine::Gameplay::SaveFile::Read(SavePath(), data);
    if (!result.Ok()) {
        if (result.status != Engine::Gameplay::SaveStatus::NotFound) {
            Log::Warning("[platformer] save unavailable: ", result.error);
        }
        return false;
    }
    const std::int64_t index = data.GetInt("level", -1);
    return data.GetInt("schema", 0) == kSaveSchema && index >= 0 && index < kLevelCount;
}

void Game::Impl::SaveProgress(int levelIndex, bool keepCheckpoint) {
    Engine::Gameplay::SaveData data;
    data.SetInt("schema", kSaveSchema);
    data.SetInt("level", levelIndex);
    data.SetInt("coins.banked",
                stats.coins - (keepCheckpoint && level ? level->coinsCollected : 0));
    data.SetInt("deaths", stats.deaths);
    data.SetInt("stomps", stats.stomps);
    data.SetInt("ticks", static_cast<std::int64_t>(tick));
    if (keepCheckpoint && level) {
        level->checkpoints.Store(data, "checkpoint");
        data.SetString("level.coins", level->CoinMask());
    }
    std::string error;
    if (Engine::Gameplay::SaveFile::Write(SavePath(), data, error)) {
        ++stats.saves;
    } else {
        Log::Error("[platformer] save failed: ", error);
    }
}

// ---------------------------------------------------------------------------
// Level loading
// ---------------------------------------------------------------------------

int Game::Impl::CountLevelCoins(int index) {
    Render2D::TiledMap map;
    std::string error;
    if (!Render2D::TiledLoader::Load(*assets, kLevelPaths[index], map, error)) {
        throw std::runtime_error(std::string("could not load ") + kLevelPaths[index] + ": " +
                                 error);
    }
    int coins = 0;
    for (const Render2D::TiledLayer &layer : map.layers) {
        for (const Render2D::TiledObject &object : layer.objects) {
            coins += object.type == "coin" ? 1 : 0;
        }
    }
    return coins;
}

void Game::Impl::LoadLevel(int index, const Engine::Gameplay::SaveData *resume) {
    UnloadLevel();
    auto loaded = std::make_unique<Level>();
    Level &lv = *loaded;
    lv.index = index;
    std::string error;
    if (!Render2D::TiledLoader::Load(*assets, kLevelPaths[index], lv.map, error)) {
        throw std::runtime_error(std::string("could not load ") + kLevelPaths[index] + ": " +
                                 error);
    }
    lv.bounds = {0.0f, 0.0f, static_cast<float>(lv.map.width * lv.map.tileWidth),
                 static_cast<float>(lv.map.height * lv.map.tileHeight)};

    for (std::size_t i = 0; i < lv.map.layers.size(); ++i) {
        const Render2D::TiledLayer &layer = lv.map.layers[i];
        if (!layer.IsTileLayer()) {
            continue;
        }
        Level::Layer built;
        if (!lv.map.BuildTilemap(i, built.tilemap)) {
            throw std::runtime_error("invalid tile layer '" + layer.name + "'");
        }
        if (layer.name == "solid") {
            lv.world.AddTileGrid(built.tilemap, {}, {kLayerWorld, ~0u});
        } else if (layer.name == "oneway") {
            // Merge horizontal runs into single one-way colliders.
            for (int y = 0; y < built.tilemap.height; ++y) {
                int start = -1;
                for (int x = 0; x <= built.tilemap.width; ++x) {
                    const bool filled = x < built.tilemap.width && built.tilemap.GetTile(x, y) != 0;
                    if (filled && start < 0) {
                        start = x;
                    } else if (!filled && start >= 0) {
                        Physics2D::Collider plank;
                        plank.bounds = {static_cast<float>(start) * kTile,
                                        static_cast<float>(y) * kTile,
                                        static_cast<float>(x - start) * kTile, 4.0f};
                        plank.filter = {kLayerWorld, ~0u};
                        plank.oneWay = true;
                        lv.world.Add(plank);
                        start = -1;
                    }
                }
            }
        }
        lv.layers.push_back(std::move(built));
    }

    bool haveSpawn = false;
    for (const Render2D::TiledLayer &layer : lv.map.layers) {
        if (!layer.IsObjectLayer()) {
            continue;
        }
        for (const Render2D::TiledObject &object : layer.objects) {
            const Rect rect{object.x, object.y, object.width, object.height};
            if (object.type == "spawn") {
                lv.spawn = {object.x, object.y};
                haveSpawn = true;
            } else if (object.type == "coin") {
                Coin coin;
                coin.body = lv.world.Add({rect, {kLayerPickup, kLayerPlayer}, true, false});
                coin.entity = lv.scene.CreateEntity();
                lv.scene.Add(coin.entity, Scene::Transform2D{{rect.x - 4.0f, rect.y - 4.0f}});
                lv.scene.Add(coin.entity, Scene::Sprite{kSpriteSheet, Cell(0, 2), kWhite, 20});
                lv.scene.Add(coin.entity, Scene::Tag{object.name});
                lv.coinByBody[coin.body] = lv.coins.size();
                lv.coins.push_back(coin);
            } else if (object.type == "enemy") {
                Enemy enemy;
                enemy.body = lv.world.Add({rect, {kLayerEnemy, kLayerWorld}});
                Engine::Gameplay::CharacterTuning tuning;
                tuning.speed = 28.0f;
                tuning.gravity = 900.0f;
                tuning.jumpSpeed = 0.0f;
                tuning.maxFallSpeed = 480.0f;
                tuning.coyoteTime = 0.0f;
                tuning.jumpBuffer = 0.0f;
                tuning.jumpReleaseFactor = 1.0f;
                enemy.controller =
                    std::make_unique<Engine::Gameplay::CharacterController>(enemy.body, tuning);
                enemy.entity = lv.scene.CreateEntity();
                lv.scene.Add(enemy.entity,
                             Scene::Transform2D{{rect.x - 1.0f, rect.Bottom() - 16.0f}});
                lv.scene.Add(enemy.entity, Scene::Sprite{kSpriteSheet, Cell(2, 1), kWhite, 30});
                lv.scene.Add(enemy.entity, Scene::Tag{object.name});
                enemy.previous = {rect.x, rect.y};
                lv.enemies.push_back(std::move(enemy));
            } else if (object.type == "checkpoint" || object.type == "goal" ||
                       object.type == "hazard") {
                Marker marker;
                marker.kind = object.type == "checkpoint" ? Marker::Kind::Checkpoint
                              : object.type == "goal"     ? Marker::Kind::Goal
                                                          : Marker::Kind::Hazard;
                marker.id = object.name;
                marker.bounds = rect;
                marker.body = lv.world.Add({rect, {kLayerPickup, kLayerPlayer}, true, false});
                if (marker.kind != Marker::Kind::Hazard) {
                    marker.entity = lv.scene.CreateEntity();
                    const Rect source =
                        marker.kind == Marker::Kind::Goal ? Cell(7, 0, 1, 3) : Cell(4, 2);
                    lv.scene.Add(marker.entity,
                                 Scene::Transform2D{{rect.x, rect.Bottom() - source.height}});
                    lv.scene.Add(marker.entity, Scene::Sprite{kSpriteSheet, source, kWhite, 10});
                    lv.scene.Add(marker.entity, Scene::Tag{object.name});
                }
                lv.markerByBody[marker.body] = lv.markers.size();
                lv.markers.push_back(std::move(marker));
            }
        }
    }
    if (!haveSpawn) {
        throw std::runtime_error(std::string(kLevelPaths[index]) + " has no spawn object");
    }

    const auto clip = [](const char *name, std::vector<Rect> cells, float duration, bool loop) {
        return Clip(name, std::move(cells), duration, loop);
    };
    using Machine = Animation::AnimationStateMachine;
    Machine &anim = lv.animation;
    const auto idle = anim.AddState("idle", clip("idle", {Cell(0, 0), Cell(1, 0)}, 0.4f, true));
    const auto run = anim.AddState(
        "run", clip("run", {Cell(2, 0), Cell(3, 0), Cell(4, 0), Cell(5, 0)}, 0.09f, true));
    const auto jump = anim.AddState("jump", clip("jump", {Cell(6, 0)}, 0.2f, true));
    const auto fall = anim.AddState("fall", clip("fall", {Cell(0, 1)}, 0.2f, true));
    const auto hurt = anim.AddState("hurt", clip("hurt", {Cell(1, 1)}, 0.2f, true));
    anim.AddTransition(Machine::kAnyState, hurt, {{"hurt", Machine::Compare::Triggered, 0}});
    anim.AddTransition(hurt, idle, {{"respawn", Machine::Compare::Triggered, 0}});
    for (const auto grounded : {idle, run}) {
        anim.AddTransition(
            grounded, jump,
            {{"grounded", Machine::Compare::Equal, 0}, {"vy", Machine::Compare::Less, 0}});
        anim.AddTransition(
            grounded, fall,
            {{"grounded", Machine::Compare::Equal, 0}, {"vy", Machine::Compare::GreaterEqual, 0}});
    }
    anim.AddTransition(idle, run, {{"speed", Machine::Compare::Greater, 10}});
    anim.AddTransition(run, idle, {{"speed", Machine::Compare::LessEqual, 10}});
    anim.AddTransition(jump, fall, {{"vy", Machine::Compare::GreaterEqual, 0}});
    anim.AddTransition(jump, idle, {{"grounded", Machine::Compare::Equal, 1}});
    anim.AddTransition(fall, idle, {{"grounded", Machine::Compare::Equal, 1}});
    anim.SetBool("grounded", true);
    anim.Start(idle);

    lv.checkpoints.Reset(lv.spawn);
    Vec2 start = lv.spawn;
    if (resume != nullptr) {
        Engine::Gameplay::CheckpointTracker restored;
        if (restored.Restore(*resume, "checkpoint") && restored.HasCheckpoint()) {
            lv.checkpoints = restored;
            start = restored.GetRespawn();
            for (Marker &marker : lv.markers) {
                if (marker.kind == Marker::Kind::Checkpoint && marker.id == restored.GetId()) {
                    marker.lit = true;
                }
            }
        }
        const std::string mask = resume->GetString("level.coins");
        for (std::size_t i = 0; i < lv.coins.size() && i < mask.size(); ++i) {
            if (mask[i] == '1') {
                lv.coins[i].collected = true;
                lv.world.Remove(lv.coins[i].body);
                lv.scene.DestroyEntity(lv.coins[i].entity);
                ++lv.coinsCollected;
            }
        }
    }
    stats.coinsAvailable += static_cast<int>(lv.coins.size());

    Engine::Gameplay::CameraFollowSettings follow;
    follow.deadZone = {40.0f, 48.0f};
    follow.offset = {0.0f, -24.0f};
    follow.smoothing = 9.0f;
    follow.bounds = lv.bounds;
    follow.clampToBounds = true;
    lv.camera.SetSettings(follow);

    level = std::move(loaded);
    SpawnPlayer(start);
    level->camera.Snap({start.x + kPlayerSize.x * 0.5f, start.y + kPlayerSize.y},
                       {kViewWidth, kViewHeight});
    level->cameraPrevious = level->camera.GetCentre();

    if (Rendering()) {
        level->tileset = assets->Load<Assets::TextureAsset>(level->map.tilesetImage);
        const Assets::TextureAsset *tiles = assets->Get(level->tileset);
        level->hasTileset = tiles != nullptr && !tiles->IsPlaceholder();
        if (!level->hasTileset) {
            throw std::runtime_error("missing tileset " + level->map.tilesetImage);
        }
        for (Level::Layer &layer : level->layers) {
            layer.renderer = std::make_unique<Render2D::TilemapRenderer>();
            if (!layer.renderer->Build(*device, layer.tilemap, tiles->GetTexture())) {
                throw std::runtime_error("could not build tilemap renderer");
            }
        }
    }
    UpdateEntityVisuals();
    Log::Info("[platformer] level ", index + 1, " loaded: ", level->coins.size(), " coins, ",
              level->enemies.size(), " enemies");
}

void Game::Impl::UnloadLevel() {
    if (!level) {
        return;
    }
    for (Level::Layer &layer : level->layers) {
        if (layer.renderer) {
            layer.renderer->Destroy();
        }
    }
    if (level->hasTileset && assets) {
        assets->Release(level->tileset);
    }
    level->scene.Clear();
    level.reset();
    particles.clear();
}

void Game::Impl::SpawnPlayer(Vec2 position) {
    Level &lv = *level;
    if (lv.player != 0) {
        lv.world.Remove(lv.player);
    }
    Physics2D::Collider body;
    body.bounds = {position.x, position.y, kPlayerSize.x, kPlayerSize.y};
    body.filter = {kLayerPlayer, kLayerWorld | kLayerPickup};
    lv.player = lv.world.Add(body);
    Engine::Gameplay::CharacterTuning tuning;
    tuning.speed = 120.0f;
    tuning.gravity = 900.0f;
    tuning.jumpSpeed = 330.0f;
    tuning.maxFallSpeed = 480.0f;
    tuning.coyoteTime = 0.1f;
    tuning.jumpBuffer = 0.12f;
    tuning.jumpReleaseFactor = 0.45f;
    lv.controller = std::make_unique<Engine::Gameplay::CharacterController>(lv.player, tuning);
    if (!lv.playerEntity.IsValid() || !lv.scene.IsAlive(lv.playerEntity)) {
        lv.playerEntity = lv.scene.CreateEntity();
        lv.scene.Add(lv.playerEntity, Scene::Transform2D{});
        lv.scene.Add(lv.playerEntity, Scene::Sprite{kSpriteSheet, Cell(0, 0), kWhite, 40});
        lv.scene.Add(lv.playerEntity, Scene::Tag{"player"});
    }
    lv.playerPrevious = position;
    lv.playerPreviousBottom = position.y + kPlayerSize.y;
    lv.deathTicks = 0;
}

void Game::Impl::Burst(Vec2 at, Render::Color color, std::size_t count, float speed) {
    if (!Rendering()) {
        return; // particles are visual only; headless runs skip them entirely
    }
    Render2D::ParticleSettings settings;
    settings.capacity = count;
    settings.lifetimeMin = 0.3f;
    settings.lifetimeMax = 0.6f;
    settings.velocityMin = {-speed, -speed * 1.4f};
    settings.velocityMax = {speed, -speed * 0.2f};
    settings.gravity = {0.0f, 320.0f};
    settings.sizeStart = 3.0f;
    settings.sizeEnd = 0.5f;
    settings.colorStart = color;
    settings.colorEnd = {color.r, color.g, color.b, 0.0f};
    settings.source = kParticleTexel;
    settings.layer = 60;
    auto emitter = std::make_unique<Render2D::ParticleEmitter>(settings, particleSeed++);
    emitter->SetPosition(at);
    emitter->Burst(count);
    particles.push_back(std::move(emitter));
}

void Game::Impl::CollectCoin(std::size_t index) {
    Level &lv = *level;
    Coin &coin = lv.coins[index];
    if (coin.collected) {
        return;
    }
    coin.collected = true;
    const Physics2D::Collider *collider = lv.world.Get(coin.body);
    const Vec2 centre =
        collider != nullptr ? Vec2{collider->bounds.x + 4.0f, collider->bounds.y + 4.0f} : Vec2{};
    lv.world.Remove(coin.body);
    lv.scene.DestroyEntity(coin.entity);
    ++lv.coinsCollected;
    ++stats.coins;
    PlaySound("coin");
    Burst(centre, kGold, 10, 50.0f);
}

void Game::Impl::ActivateMarker(std::size_t index) {
    Level &lv = *level;
    Marker &marker = lv.markers[index];
    switch (marker.kind) {
    case Marker::Kind::Hazard:
        KillPlayer();
        break;
    case Marker::Kind::Checkpoint: {
        const Vec2 respawn{marker.bounds.x + 3.0f, marker.bounds.Bottom() - kPlayerSize.y};
        if (lv.checkpoints.Activate(marker.id, respawn)) {
            for (Marker &other : lv.markers) {
                other.lit = other.kind == Marker::Kind::Checkpoint && other.id == marker.id;
            }
            ++stats.checkpoints;
            PlaySound("checkpoint");
            Burst({marker.bounds.x + 4.0f, marker.bounds.y + 6.0f}, kGold, 16, 40.0f);
            SaveProgress(lv.index, true);
        }
        break;
    }
    case Marker::Kind::Goal:
        if (!lv.complete) {
            lv.complete = true;
            ++stats.levelsCompleted;
            PlaySound("goal");
            Burst({marker.bounds.x + 8.0f, marker.bounds.y + 8.0f}, kWhite, 24, 60.0f);
        }
        break;
    }
}

void Game::Impl::KillPlayer() {
    Level &lv = *level;
    if (lv.deathTicks > 0 || lv.complete) {
        return;
    }
    lv.deathTicks = kDeathTicks;
    ++stats.deaths;
    lv.animation.SetTrigger("hurt");
    PlaySound("hurt");
    const Rect bounds = lv.PlayerBounds();
    Burst({bounds.x + 5.0f, bounds.y + 7.0f}, {1.0f, 0.45f, 0.4f, 1.0f}, 20, 70.0f);
}

void Game::Impl::Respawn() {
    Level &lv = *level;
    SpawnPlayer(lv.checkpoints.GetRespawn());
    lv.animation.SetTrigger("respawn");
    const Vec2 target = lv.checkpoints.GetRespawn();
    lv.camera.Snap({target.x + kPlayerSize.x * 0.5f, target.y + kPlayerSize.y},
                   {kViewWidth, kViewHeight});
    lv.cameraPrevious = lv.camera.GetCentre();
}

void Game::Impl::StepLevel(float dt) {
    Level &lv = *level;
    ++lv.levelTicks;
    lv.cameraPrevious = lv.camera.GetCentre();
    const Rect before = lv.PlayerBounds();
    lv.playerPrevious = {before.x, before.y};
    lv.playerPreviousBottom = before.Bottom();
    for (Enemy &enemy : lv.enemies) {
        if (const Physics2D::Collider *collider = lv.world.Get(enemy.body)) {
            enemy.previous = {collider->bounds.x, collider->bounds.y};
        }
    }

    if (restartFromCheckpoint) {
        restartFromCheckpoint = false;
        Respawn();
        return;
    }

    lv.world.BeginStep();

    // Enemies: walk, turn at walls and ledges.
    for (Enemy &enemy : lv.enemies) {
        if (!enemy.alive) {
            if (enemy.squashTicks > 0 && --enemy.squashTicks == 0 &&
                lv.scene.IsAlive(enemy.entity)) {
                lv.scene.DestroyEntity(enemy.entity);
            }
            continue;
        }
        const Physics2D::Collider *collider = lv.world.Get(enemy.body);
        if (collider == nullptr) {
            continue;
        }
        const Rect box = collider->bounds;
        const float front = enemy.direction < 0.0f ? box.x - 2.0f : box.Right() + 2.0f;
        const Physics2D::Hit ground = lv.world.RayCast({front, box.Bottom() - 1.0f}, {0.0f, 10.0f},
                                                       {kLayerEnemy, kLayerWorld});
        bool hazardAhead = false;
        for (const Marker &marker : lv.markers) {
            if (marker.kind == Marker::Kind::Hazard &&
                marker.bounds.Contains(front, box.Bottom() - 2.0f)) {
                hazardAhead = true;
                break;
            }
        }
        if (ground.body == 0 || hazardAhead || front < lv.bounds.x + 1.0f ||
            front > lv.bounds.Right() - 1.0f) {
            enemy.direction = -enemy.direction; // turn at ledges, spikes, and level edges
        }
        Engine::Gameplay::CharacterInput command;
        command.horizontal = enemy.direction;
        enemy.controller->Step(lv.world, command, dt);
        if (enemy.controller->GetVelocity().x == 0.0f) {
            enemy.direction = -enemy.direction; // blocked by a wall
        }
        enemy.animator.Update(dt);
    }

    // Player.
    bool jumped = false;
    if (lv.deathTicks > 0) {
        if (--lv.deathTicks == 0) {
            lv.world.EndStep();
            Respawn();
            return;
        }
    } else if (!lv.complete) {
        Engine::Gameplay::CharacterInput command;
        command.horizontal = input.GetValue(Move);
        command.jumpPressed = input.WasPressed(Jump);
        command.jumpHeld = input.IsDown(Jump);
        command.dropThrough = input.WasPressed(Down);
        const bool wasGrounded = lv.controller->IsGrounded();
        lv.controller->Step(lv.world, command, dt);
        jumped = wasGrounded && lv.controller->GetVelocity().y < 0.0f;
        if (command.horizontal < -0.01f) {
            lv.facingLeft = true;
        } else if (command.horizontal > 0.01f) {
            lv.facingLeft = false;
        }
    }
    lv.world.EndStep();
    if (jumped) {
        PlaySound("jump");
    }

    // Triggers: coins, checkpoints, goal, hazards.
    for (const Physics2D::TriggerEvent &event : lv.world.GetTriggerEvents()) {
        if (!event.entered || (event.first != lv.player && event.second != lv.player)) {
            continue;
        }
        const Physics2D::BodyId other = event.first == lv.player ? event.second : event.first;
        if (const auto coin = lv.coinByBody.find(other); coin != lv.coinByBody.end()) {
            CollectCoin(coin->second);
        } else if (const auto marker = lv.markerByBody.find(other);
                   marker != lv.markerByBody.end()) {
            ActivateMarker(marker->second);
        }
        if (lv.deathTicks > 0) {
            break;
        }
    }

    // Enemy contact: stomp from above, otherwise the player falls.
    const Rect player = lv.PlayerBounds();
    if (lv.deathTicks == 0 && !lv.complete) {
        for (Enemy &enemy : lv.enemies) {
            if (!enemy.alive) {
                continue;
            }
            const Physics2D::Collider *collider = lv.world.Get(enemy.body);
            if (collider == nullptr || !Intersects(player, collider->bounds)) {
                continue;
            }
            const bool falling = lv.controller->GetVelocity().y > 0.0f;
            if (falling && lv.playerPreviousBottom <= collider->bounds.y + 6.0f) {
                enemy.alive = false;
                enemy.squashTicks = 30;
                const Rect squashed = collider->bounds;
                lv.world.Remove(enemy.body);
                enemy.body = 0;
                if (Scene::Transform2D *transform =
                        lv.scene.Get<Scene::Transform2D>(enemy.entity)) {
                    transform->position = {squashed.x - 1.0f, squashed.Bottom() - 16.0f};
                }
                lv.controller->Launch(kStompBounce);
                ++stats.stomps;
                PlaySound("stomp");
                Burst({squashed.x + 7.0f, squashed.Bottom() - 2.0f}, kWhite, 12, 45.0f);
            } else {
                KillPlayer();
                break;
            }
        }
    }

    // Falling out of the level.
    if (lv.deathTicks == 0 && player.y > lv.bounds.Bottom() + 24.0f) {
        KillPlayer();
    }

    // Animation parameters.
    const Vec2 velocity = lv.controller->GetVelocity();
    lv.animation.SetFloat("speed", std::fabs(velocity.x));
    lv.animation.SetFloat("vy", velocity.y);
    lv.animation.SetBool("grounded", lv.controller->IsGrounded());
    lv.animation.Update(dt);

    // Camera follows the feet; it freezes while the death animation plays.
    if (lv.deathTicks == 0) {
        lv.camera.Update({player.x + player.width * 0.5f, player.Bottom()},
                         {kViewWidth, kViewHeight}, dt);
    }
    UpdateEntityVisuals();
}

void Game::Impl::UpdateEntityVisuals() {
    Level &lv = *level;
    const Rect player = lv.PlayerBounds();
    if (Scene::Transform2D *transform = lv.scene.Get<Scene::Transform2D>(lv.playerEntity)) {
        transform->position = {player.x - 3.0f, player.Bottom() - 16.0f};
    }
    if (Scene::Sprite *sprite = lv.scene.Get<Scene::Sprite>(lv.playerEntity)) {
        if (const Animation::AnimationFrame *frame = lv.animation.GetFrame()) {
            sprite->source = frame->source;
        }
        sprite->flipX = lv.facingLeft;
    }
    const int coinFrame = static_cast<int>((tick / 8u) % 4u);
    for (const Coin &coin : lv.coins) {
        if (Scene::Sprite *sprite = lv.scene.Get<Scene::Sprite>(coin.entity)) {
            sprite->source = Cell(coinFrame, 2);
        }
    }
    for (Enemy &enemy : lv.enemies) {
        Scene::Sprite *sprite = lv.scene.Get<Scene::Sprite>(enemy.entity);
        if (sprite == nullptr) {
            continue;
        }
        if (!enemy.alive) {
            sprite->source = Cell(4, 1);
            continue;
        }
        if (const Physics2D::Collider *collider = lv.world.Get(enemy.body)) {
            if (Scene::Transform2D *transform = lv.scene.Get<Scene::Transform2D>(enemy.entity)) {
                transform->position = {collider->bounds.x - 1.0f,
                                       collider->bounds.Bottom() - 16.0f};
            }
        }
        sprite->source = Cell(2 + static_cast<int>((tick / 15u) % 2u), 1);
        sprite->flipX = enemy.direction > 0.0f;
    }
    for (const Marker &marker : lv.markers) {
        if (marker.kind != Marker::Kind::Checkpoint) {
            continue;
        }
        if (Scene::Sprite *sprite = lv.scene.Get<Scene::Sprite>(marker.entity)) {
            sprite->source = Cell(marker.lit ? 5 : 4, 2);
        }
    }
}

void Game::Impl::HashTick() {
    hash.Int(static_cast<std::int64_t>(tick));
    hash.Int(static_cast<std::int64_t>(stack.GetSize()));
    if (const GameState *top = stack.GetTop()) {
        hash.Bytes(top->GetName(), std::strlen(top->GetName()));
    }
    hash.Int(stats.coins);
    hash.Int(stats.deaths);
    hash.Int(stats.stomps);
    hash.Int(stats.levelsCompleted);
    if (level) {
        const Rect player = level->PlayerBounds();
        hash.Int(level->index);
        hash.Float(player.x);
        hash.Float(player.y);
        hash.Float(level->controller->GetVelocity().x);
        hash.Float(level->controller->GetVelocity().y);
        hash.Int(level->deathTicks);
        for (const Enemy &enemy : level->enemies) {
            if (const Physics2D::Collider *collider = level->world.Get(enemy.body)) {
                hash.Float(collider->bounds.x);
                hash.Float(collider->bounds.y);
            }
        }
    }
}

// ---------------------------------------------------------------------------
// Rendering helpers
// ---------------------------------------------------------------------------

const Render::Texture2D *Game::Impl::SpriteTexture() const {
    if (!hasSprites) {
        return nullptr;
    }
    const Assets::TextureAsset *asset = assets->Get(sprites);
    return asset != nullptr ? &asset->GetTexture() : nullptr;
}

void Game::Impl::DrawTexture(const Rect &source, const Rect &destination, bool flip, int layer,
                             Render::Color tint) {
    if (const Render::Texture2D *texture = SpriteTexture()) {
        batch.Draw(*texture, source, destination, tint, 0.0f, {}, flip, false, layer);
    }
}

void Game::Impl::BeginUi() { batch.Begin(uiCamera); }
void Game::Impl::EndUi() { batch.End(); }

void Game::Impl::DrawCentredText(const std::string &message, float y, float scale,
                                 Render::Color color) {
    const float width = static_cast<float>(message.size()) * 8.0f * scale;
    text.Draw(batch, message, {(kViewWidth - width) * 0.5f, y}, color, scale, 3000);
}

void Game::Impl::DrawCanvas(const UI::Canvas &canvas, int layer, bool opaque) {
    UI::Style style;
    if (opaque) {
        style.panel.a = 1.0f;
    }
    ui.Draw(batch, text, canvas, style, layer);
}

void Game::Impl::DrawBackdrop(Vec2 centre) {
    // Parallax layers: clouds, far hills, near hills. Shapes come from a fixed
    // profile so the backdrop is identical on every run.
    struct Layer {
        float parallax;
        float base;
        float amplitude;
        Render::Color color;
    };
    const Layer layers[] = {{0.15f, 70.0f, 18.0f, {0.52f, 0.74f, 0.92f, 1.0f}},
                            {0.40f, 46.0f, 22.0f, {0.44f, 0.70f, 0.60f, 1.0f}}};
    batch.Begin(backdropCamera);
    backdropCamera.SetPosition({kViewWidth * 0.5f, kViewHeight * 0.5f});
    for (int cloud = 0; cloud < 6; ++cloud) {
        const float span = kViewWidth + 120.0f;
        float x = std::fmod(static_cast<float>(cloud) * 97.0f - centre.x * 0.08f, span);
        if (x < 0.0f) {
            x += span;
        }
        x -= 60.0f;
        const float y = 22.0f + static_cast<float>((cloud * 37) % 40);
        DrawTexture(kParticleTexel, {std::round(x), y, 34.0f, 8.0f}, false, -90,
                    {1.0f, 1.0f, 1.0f, 0.85f});
        DrawTexture(kParticleTexel, {std::round(x) + 8.0f, y - 5.0f, 18.0f, 6.0f}, false, -90,
                    {1.0f, 1.0f, 1.0f, 0.85f});
    }
    int layerIndex = 0;
    for (const Layer &layer : layers) {
        const float offset = centre.x * layer.parallax;
        const float column = 8.0f;
        const float first = std::floor(offset / column);
        for (int i = -1; i <= static_cast<int>(kViewWidth / column) + 1; ++i) {
            const float worldColumn = first + static_cast<float>(i);
            const float height =
                layer.base + layer.amplitude * (std::sin(worldColumn * 0.21f) +
                                                0.5f * std::sin(worldColumn * 0.53f));
            const float x = worldColumn * column - offset;
            DrawTexture(kParticleTexel,
                        {std::round(x), std::round(kViewHeight - height), column, height}, false,
                        -80 + layerIndex, layer.color);
        }
        ++layerIndex;
    }
    batch.End();
}

void Game::Impl::DrawLevel(float alpha) {
    Level &lv = *level;
    const Vec2 centre = Lerp(lv.cameraPrevious, lv.camera.GetCentre(), alpha);
    DrawBackdrop(centre);
    worldCamera.SetPosition({std::round(centre.x), std::round(centre.y)});
    for (Level::Layer &layer : lv.layers) {
        if (layer.renderer) {
            layer.renderer->Draw(*device, worldCamera);
        }
    }
    batch.Begin(worldCamera);
    const Rect player = lv.PlayerBounds();
    const Vec2 playerNow{player.x, player.y};
    for (const Scene::Entity entity : lv.scene.View<Scene::Sprite>()) {
        const Scene::Sprite *sprite = lv.scene.Get<Scene::Sprite>(entity);
        const Scene::Transform2D *transform = lv.scene.Get<Scene::Transform2D>(entity);
        if (sprite == nullptr || transform == nullptr) {
            continue;
        }
        Vec2 position = transform->position;
        if (entity == lv.playerEntity) {
            if (lv.deathTicks > 0 && (lv.deathTicks / 4) % 2 == 0) {
                continue; // blink while dying
            }
            position =
                Lerp(lv.playerPrevious, playerNow, alpha) + Vec2{-3.0f, kPlayerSize.y - 16.0f};
        }
        DrawTexture(sprite->source,
                    {std::round(position.x), std::round(position.y), sprite->source.width,
                     sprite->source.height},
                    sprite->flipX, sprite->layer, sprite->tint);
    }
    if (const Render::Texture2D *texture = SpriteTexture()) {
        for (const auto &emitter : particles) {
            emitter->Draw(batch, *texture);
        }
    }
    if (showColliders && (debugDraw.IsValid() || debugDraw.Create())) {
        lv.world.Draw(debugDraw, batch); // green solids, yellow triggers
    }
    batch.End();
}

// ---------------------------------------------------------------------------
// States
// ---------------------------------------------------------------------------

namespace {

class TitleState;
class PlayState;

class MenuState : public GameState {
  public:
    explicit MenuState(Game::Impl &game) : m_Game(game) {}

  protected:
    UI::WidgetId AddButton(float y, const std::string &label) {
        return m_Canvas.AddButton({100.0f, y, 120.0f, 16.0f}, label);
    }
    Game::Impl &m_Game;
    UI::Canvas m_Canvas;
};

std::unique_ptr<GameState> MakeTitle(Game::Impl &game);
std::unique_ptr<GameState> MakePlay(Game::Impl &game, int level, bool resume);
std::unique_ptr<GameState> MakeVictory(Game::Impl &game);

class ControlsState final : public MenuState {
  public:
    explicit ControlsState(Game::Impl &game) : MenuState(game) {
        m_Canvas.AddPanel({60.0f, 24.0f, 200.0f, 148.0f});
        m_Status =
            m_Canvas.AddLabel({60.0f, 30.0f, 200.0f, 12.0f}, "CONTROLS", UI::TextAlign::Center);
        float y = 46.0f;
        for (Row &row : m_Rows) {
            row.button = AddButton(y, "");
            y += 18.0f;
        }
        m_Reset = AddButton(y + 4.0f, "RESET DEFAULTS");
        m_Back = AddButton(y + 22.0f, "BACK");
        Refresh();
        m_Canvas.SetFocus(m_Rows[0].button);
    }
    const char *GetName() const noexcept override { return "controls"; }

    void FixedUpdate(GameStateStack &stack, float) override {
        ActionMap &actions = m_Game.actions;
        switch (actions.GetRebindStatus()) {
        case ActionMap::RebindStatus::Listening:
            return;
        case ActionMap::RebindStatus::Captured:
            actions.AcknowledgeRebind();
            m_Game.SaveBindings();
            m_Game.PlaySound("menu");
            Refresh();
            m_Canvas.SetText(m_Status, "SAVED");
            return;
        case ActionMap::RebindStatus::Cancelled:
            actions.AcknowledgeRebind();
            Refresh();
            m_Canvas.SetText(m_Status, "CANCELLED");
            return;
        case ActionMap::RebindStatus::Idle:
            break;
        }
        const UI::UpdateResult result = m_Canvas.Update(m_Game.Navigation());
        if (result.focusChanged) {
            m_Game.PlaySound("menu");
        }
        if (result.cancelled || result.activated == m_Back) {
            stack.Pop();
            return;
        }
        if (result.activated == m_Reset) {
            m_Game.ApplyDefaultBindings();
            m_Game.SaveBindings();
            Refresh();
            m_Canvas.SetText(m_Status, "DEFAULTS RESTORED");
            return;
        }
        for (const Row &row : m_Rows) {
            if (result.activated == row.button) {
                const std::size_t slot = Slot(row);
                if (actions.BeginRebind(row.action, slot, row.scale)) {
                    m_Canvas.SetText(row.button, std::string(row.label) + ": ...");
                    m_Canvas.SetText(m_Status, "PRESS A KEY  (ESC CANCELS)");
                }
            }
        }
    }

    void Render(GameStateStack &) override {
        m_Game.BeginUi();
        m_Game.DrawCanvas(m_Canvas, 2000);
        m_Game.EndUi();
    }

  private:
    struct Row {
        const char *label;
        ActionId action;
        float scale;
        UI::WidgetId button = 0;
    };

    std::size_t Slot(const Row &row) const {
        const auto &bindings = m_Game.actions.GetBindings(row.action);
        for (std::size_t i = 0; i < bindings.size(); ++i) {
            if (bindings[i].device == BindingDevice::Key &&
                (bindings[i].scale < 0.0f) == (row.scale < 0.0f)) {
                return i;
            }
        }
        return bindings.size();
    }

    void Refresh() {
        for (const Row &row : m_Rows) {
            const auto &bindings = m_Game.actions.GetBindings(row.action);
            const std::size_t slot = Slot(row);
            const std::string key = slot < bindings.size() ? bindings[slot].GetLabel() : "NONE";
            std::string label = std::string(row.label) + ": " + key;
            std::transform(label.begin(), label.end(), label.begin(), [](char c) {
                return static_cast<char>(std::toupper(static_cast<unsigned char>(c)));
            });
            m_Canvas.SetText(row.button, label);
        }
        m_Canvas.SetText(m_Status, "CONTROLS");
    }

    std::array<Row, 5> m_Rows{{{"JUMP", Jump, 1.0f},
                               {"LEFT", Move, -1.0f},
                               {"RIGHT", Move, 1.0f},
                               {"DOWN", Down, 1.0f},
                               {"PAUSE", Pause, 1.0f}}};
    UI::WidgetId m_Reset = 0;
    UI::WidgetId m_Back = 0;
    UI::WidgetId m_Status = 0;
};

class TitleState final : public MenuState {
  public:
    explicit TitleState(Game::Impl &game) : MenuState(game) {
        m_Canvas.AddPanel({90.0f, 84.0f, 140.0f, 84.0f});
        m_Continue = AddButton(90.0f, "CONTINUE");
        m_NewGame = AddButton(108.0f, "NEW GAME");
        m_Controls = AddButton(126.0f, "CONTROLS");
        m_Quit = AddButton(144.0f, "QUIT");
    }
    const char *GetName() const noexcept override { return "title"; }

    void OnEnter(GameStateStack &) override { RefreshContinue(); }
    void OnResume(GameStateStack &) override { RefreshContinue(); }

    void FixedUpdate(GameStateStack &stack, float) override {
        ++m_Ticks;
        const UI::UpdateResult result = m_Canvas.Update(m_Game.Navigation());
        if (result.focusChanged) {
            m_Game.PlaySound("menu");
        }
        if (result.activated == m_Continue) {
            stack.Replace(MakePlay(m_Game, -1, true));
        } else if (result.activated == m_NewGame) {
            std::string error;
            Engine::Gameplay::SaveFile::Delete(m_Game.SavePath(), error);
            const int restarts = m_Game.stats.restarts;
            m_Game.stats = GameStats{};
            m_Game.stats.restarts = restarts;
            stack.Replace(MakePlay(m_Game, 0, false));
        } else if (result.activated == m_Controls) {
            stack.Push(std::make_unique<ControlsState>(m_Game));
        } else if (result.activated == m_Quit) {
            m_Game.quit = true;
        }
    }

    void Render(GameStateStack &) override {
        m_Game.BeginUi();
        m_Game.DrawCentredText("LUMEN LEAP", 34.0f, 3.0f, kGold);
        m_Game.DrawCentredText("A GAMEENGINE 2D VERTICAL SLICE", 64.0f, 1.0f, kWhite);
        m_Game.DrawCanvas(m_Canvas, 2000);
        const float bob = static_cast<float>((m_Ticks / 20) % 2);
        m_Game.DrawTexture(Cell(0, 0), {40.0f, 120.0f + bob, 32.0f, 32.0f}, false, 2100);
        m_Game.DrawTexture(Cell(2, 1), {248.0f, 136.0f, 32.0f, 32.0f}, true, 2100);
        m_Game.EndUi();
    }

  private:
    void RefreshContinue() {
        const bool available = m_Game.HasContinue();
        m_Canvas.SetEnabled(m_Continue, available);
        m_Canvas.SetFocus(available ? m_Continue : m_NewGame);
    }

    UI::WidgetId m_Continue = 0, m_NewGame = 0, m_Controls = 0, m_Quit = 0;
    int m_Ticks = 0;
};

class PauseState final : public MenuState {
  public:
    explicit PauseState(Game::Impl &game) : MenuState(game) {
        m_Canvas.AddPanel({100.0f, 50.0f, 120.0f, 86.0f});
        m_Canvas.AddLabel({100.0f, 56.0f, 120.0f, 12.0f}, "PAUSED", UI::TextAlign::Center);
        m_Resume = AddButton(74.0f, "RESUME");
        m_Restart = AddButton(94.0f, "CHECKPOINT");
        m_Title = AddButton(114.0f, "QUIT TO TITLE");
        m_Canvas.SetFocus(m_Resume);
    }
    const char *GetName() const noexcept override { return "pause"; }
    bool IsOverlay() const noexcept override { return true; }

    void FixedUpdate(GameStateStack &stack, float) override {
        const ActionFrame &input = m_Game.input;
        const UI::UpdateResult result = m_Canvas.Update(m_Game.Navigation());
        if (result.focusChanged) {
            m_Game.PlaySound("menu");
        }
        if (result.cancelled || input.WasPressed(Pause) || result.activated == m_Resume) {
            stack.Pop();
        } else if (result.activated == m_Restart) {
            m_Game.restartFromCheckpoint = true;
            stack.Pop();
        } else if (result.activated == m_Title) {
            stack.Clear();
            stack.Push(MakeTitle(m_Game));
        }
    }

    void Render(GameStateStack &) override {
        m_Game.BeginUi();
        m_Game.DrawCanvas(m_Canvas, 4000, true);
        m_Game.EndUi();
    }

  private:
    UI::WidgetId m_Resume = 0, m_Restart = 0, m_Title = 0;
};

class LevelClearState final : public MenuState {
  public:
    explicit LevelClearState(Game::Impl &game) : MenuState(game) {
        const Level &lv = *game.level;
        m_Canvas.AddPanel({80.0f, 60.0f, 160.0f, 60.0f});
        m_Canvas.AddLabel({80.0f, 68.0f, 160.0f, 12.0f}, "LEVEL CLEAR", UI::TextAlign::Center);
        m_Canvas.AddLabel({80.0f, 86.0f, 160.0f, 12.0f},
                          "EMBERS " + std::to_string(lv.coinsCollected) + "/" +
                              std::to_string(lv.coins.size()),
                          UI::TextAlign::Center);
        m_Canvas.AddLabel({80.0f, 100.0f, 160.0f, 12.0f},
                          "TIME " + TimeText(static_cast<std::uint64_t>(lv.levelTicks)),
                          UI::TextAlign::Center);
    }
    const char *GetName() const noexcept override { return "level-clear"; }
    bool IsOverlay() const noexcept override { return true; }

    void FixedUpdate(GameStateStack &stack, float) override {
        ++m_Ticks;
        const bool skip = m_Ticks > 30 && m_Game.input.WasPressed(UiConfirm);
        if (m_Ticks < kLevelClearTicks && !skip) {
            return;
        }
        const int next = m_Game.level->index + 1;
        stack.Pop();
        if (next < Game::kLevelCount) {
            m_Game.SaveProgress(next, false);
            stack.Replace(MakePlay(m_Game, next, false));
        } else {
            std::string error;
            Engine::Gameplay::SaveFile::Delete(m_Game.SavePath(), error);
            stack.Replace(MakeVictory(m_Game));
        }
    }

    void Render(GameStateStack &) override {
        m_Game.BeginUi();
        m_Game.DrawCanvas(m_Canvas, 4000, true);
        m_Game.EndUi();
    }

  private:
    int m_Ticks = 0;
};

class PlayState final : public GameState {
  public:
    PlayState(Game::Impl &game, int level, bool resume)
        : m_Game(game), m_Level(level), m_Resume(resume) {
        m_Hud.AddPanel({0.0f, 0.0f, kViewWidth, 14.0f});
        m_Coins = m_Hud.AddLabel({2.0f, 1.0f, 110.0f, 12.0f}, "");
        m_Deaths = m_Hud.AddLabel({110.0f, 1.0f, 100.0f, 12.0f}, "", UI::TextAlign::Center);
        m_Time = m_Hud.AddLabel({214.0f, 1.0f, 106.0f, 12.0f}, "", UI::TextAlign::Right);
    }
    const char *GetName() const noexcept override { return "play"; }

    void OnEnter(GameStateStack &) override {
        if (m_Resume) {
            Engine::Gameplay::SaveData data;
            const auto result = Engine::Gameplay::SaveFile::Read(m_Game.SavePath(), data);
            if (result.Ok()) {
                m_Level = static_cast<int>(
                    std::clamp<std::int64_t>(data.GetInt("level"), 0, Game::kLevelCount - 1));
                m_Game.stats = GameStats{};
                // ENG-P1-009 (F11): an uninterrupted run counts the coins of
                // every level it entered; a continued run must show the same
                // denominator, derived from the level maps (works for saves
                // written before this fix too).
                for (int earlier = 0; earlier < m_Level; ++earlier) {
                    m_Game.stats.coinsAvailable += m_Game.CountLevelCoins(earlier);
                }
                m_Game.stats.coins = static_cast<int>(data.GetInt("coins.banked"));
                m_Game.stats.deaths = static_cast<int>(data.GetInt("deaths"));
                m_Game.stats.stomps = static_cast<int>(data.GetInt("stomps"));
                m_Game.stats.levelsCompleted = m_Level;
                m_Game.LoadLevel(m_Level, &data);
                m_Game.stats.coins += m_Game.level->coinsCollected;
            } else {
                Log::Warning("[platformer] continue failed (", result.error, "); new game");
                m_Level = 0;
                m_Game.LoadLevel(0, nullptr);
            }
        } else {
            m_Game.LoadLevel(m_Level, nullptr);
        }
        m_Game.StartMusic();
        RefreshHud();
    }
    void OnExit(GameStateStack &) override { m_Game.UnloadLevel(); }

    void FixedUpdate(GameStateStack &stack, float dt) override {
        Level &lv = *m_Game.level;
        if (m_Game.input.WasPressed(Pause) && lv.deathTicks == 0 && !lv.complete) {
            stack.Push(std::make_unique<PauseState>(m_Game));
            return;
        }
        m_Game.StepLevel(dt);
        if (lv.complete && !m_ClearShown) {
            m_ClearShown = true;
            stack.Push(std::make_unique<LevelClearState>(m_Game));
        }
        RefreshHud();
    }

    void Render(GameStateStack &) override {
        m_Game.DrawLevel(m_Game.renderAlpha);
        m_Game.BeginUi();
        m_Game.DrawCanvas(m_Hud, 2000);
        const Level &lv = *m_Game.level;
        if (lv.levelTicks < 150) {
            // Level banner fades out over its last 50 ticks.
            const float fade =
                std::clamp(static_cast<float>(150 - lv.levelTicks) / 50.0f, 0.0f, 1.0f);
            m_Game.DrawCentredText("LEVEL " + std::to_string(lv.index + 1), 52.0f, 2.0f,
                                   {kGold.r, kGold.g, kGold.b, fade});
            m_Game.DrawCentredText(kLevelTitles[lv.index], 74.0f, 1.0f, {1.0f, 1.0f, 1.0f, fade});
        }
        m_Game.EndUi();
    }

  private:
    void RefreshHud() {
        const Level &lv = *m_Game.level;
        m_Hud.SetText(m_Coins, "EMBERS " + std::to_string(lv.coinsCollected) + "/" +
                                   std::to_string(lv.coins.size()));
        m_Hud.SetText(m_Deaths, "FALLS " + std::to_string(m_Game.stats.deaths));
        m_Hud.SetText(m_Time, "L" + std::to_string(lv.index + 1) + " " +
                                  TimeText(static_cast<std::uint64_t>(lv.levelTicks)));
    }

    Game::Impl &m_Game;
    int m_Level;
    bool m_Resume;
    bool m_ClearShown = false;
    UI::Canvas m_Hud;
    UI::WidgetId m_Coins = 0, m_Deaths = 0, m_Time = 0;
};

class VictoryState final : public MenuState {
  public:
    explicit VictoryState(Game::Impl &game) : MenuState(game) {
        const GameStats &stats = game.stats;
        m_Canvas.AddPanel({60.0f, 40.0f, 200.0f, 110.0f});
        m_Canvas.AddLabel({60.0f, 48.0f, 200.0f, 12.0f}, "THE LANTERN IS LIT",
                          UI::TextAlign::Center);
        m_Canvas.AddLabel({60.0f, 70.0f, 200.0f, 12.0f},
                          "EMBERS " + std::to_string(stats.coins) + "/" +
                              std::to_string(stats.coinsAvailable),
                          UI::TextAlign::Center);
        m_Canvas.AddLabel({60.0f, 84.0f, 200.0f, 12.0f},
                          "FALLS " + std::to_string(stats.deaths) + "   STOMPS " +
                              std::to_string(stats.stomps),
                          UI::TextAlign::Center);
        m_Title = AddButton(118.0f, "TITLE");
        m_Canvas.SetFocus(m_Title);
    }
    const char *GetName() const noexcept override { return "victory"; }
    void OnEnter(GameStateStack &) override {
        m_Game.stats.victory = true;
        m_Game.victoryTicks = 0;
    }

    void FixedUpdate(GameStateStack &stack, float) override {
        if (m_Canvas.Update(m_Game.Navigation()).activated == m_Title) {
            m_Game.stats.victory = false;
            m_Game.victoryTicks = -1;
            stack.Replace(MakeTitle(m_Game));
        }
    }

    void Render(GameStateStack &) override {
        m_Game.BeginUi();
        m_Game.DrawCentredText("VICTORY", 18.0f, 2.0f, kGold);
        m_Game.DrawCanvas(m_Canvas, 2000);
        m_Game.EndUi();
    }

  private:
    UI::WidgetId m_Title = 0;
};

std::unique_ptr<GameState> MakeTitle(Game::Impl &game) {
    return std::make_unique<TitleState>(game);
}
std::unique_ptr<GameState> MakePlay(Game::Impl &game, int level, bool resume) {
    return std::make_unique<PlayState>(game, level, resume);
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
                             ? Engine::Gameplay::DefaultSaveDirectory("LumenLeap")
                             : game.options.saveDirectory;
    game.DefineActions();
}

Game::~Game() { Shutdown(); }

void Game::Initialize(Window &window) {
    Impl &game = *m_Impl;
    if (game.options.replay != nullptr) {
        const std::string version = game.options.replay->GetMetadata("simulation", "1");
        if (version != std::to_string(kSimulationVersion)) {
            Log::Warning("[platformer] replay was recorded with simulation version ", version,
                         "; this build is version ", kSimulationVersion,
                         ", so the run and its hash may differ");
        }
    }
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
        if (!game.batch.Create(*game.device, 2048) || !game.text.Create() || !game.ui.Create()) {
            throw std::runtime_error("2D renderer initialization failed");
        }
        game.worldCamera.SetVirtualResolution(kViewWidth, kViewHeight);
        game.backdropCamera.SetVirtualResolution(kViewWidth, kViewHeight);
        game.uiCamera.SetVirtualResolution(kViewWidth, kViewHeight);
        game.uiCamera.SetPosition({kViewWidth * 0.5f, kViewHeight * 0.5f});
    }
    game.assets = std::make_unique<Assets::AssetManager>(
        game.device, game.options.assetRoot.empty() ? Assets::AssetManager::ResolveRoot()
                                                    : game.options.assetRoot);
    game.assets->SetTextureFilter(Render::TextureFilter::Nearest); // pixel art
    if (game.Rendering()) {
        game.sprites = game.assets->Load<Assets::TextureAsset>(kSpriteSheet);
        const Assets::TextureAsset *sheet = game.assets->Get(game.sprites);
        game.hasSprites = sheet != nullptr && !sheet->IsPlaceholder();
        if (!game.hasSprites) {
            throw std::runtime_error(std::string("missing sprite sheet ") + kSpriteSheet);
        }
    }
    game.LoadSounds();
    if (!game.options.nullAudio) {
        try {
            game.audio = std::make_unique<Audio::AudioSystem>(false);
            game.audioIsNull = false;
        } catch (const std::exception &exception) {
            Log::Warning("[platformer] no audio device (", exception.what(),
                         "); using the null mixer");
        }
    }
    if (!game.audio) {
        game.audio = std::make_unique<Audio::AudioSystem>(true);
        game.audioIsNull = true;
    }
    game.audio->SetVolume(Audio::Bus::Master, 0.7f);
    game.audio->SetVolume(Audio::Bus::Music, 0.45f);
    game.audio->SetVolume(Audio::Bus::SFX, 0.8f);
    game.LoadBindings();
    game.stack.Push(MakeTitle(game));
    game.stack.ApplyPending();
    game.StartMusic();
}

void Game::ProcessInput(InputSystem &input) {
    Impl &game = *m_Impl;
    if (game.options.replay == nullptr) {
        game.latch.Push(game.actions.Update(input));
    }
}

void Game::FixedUpdate(float deltaTime) {
    Impl &game = *m_Impl;
    // Once quit is requested the simulation stops, so the final tick does not
    // depend on how many fixed steps the last rendered frame contained.
    if (!game.initialized || game.shutdown || game.quit) {
        return;
    }
    if (game.options.replay != nullptr) {
        if (!game.options.replay->GetFrame(static_cast<std::size_t>(game.tick), game.input)) {
            game.input.Clear();
        }
    } else {
        game.input = game.latch.Consume();
        // ENG-P1-008 (F11): a focus loss during play becomes a Pause tap in this
        // tick's frame, so it is recorded and replays pause on the same tick.
        if (game.focusPausePending) {
            game.focusPausePending = false;
            const GameState *top = game.stack.GetTop();
            if (game.level && top != nullptr && std::strcmp(top->GetName(), "play") == 0) {
                game.input.Set(Pause, false, true, true, 0);
            }
        }
    }
    if (game.options.record) {
        if (game.recording.GetFrameCount() == 0) {
            game.recording.SetMetadata("simulation", std::to_string(kSimulationVersion));
        }
        game.recording.Append(game.input);
    }
    game.stack.FixedUpdate(deltaTime);
    if (game.stack.IsEmpty()) {
        game.stack.Push(MakeTitle(game));
        game.stack.ApplyPending();
    }
    for (auto &emitter : game.particles) {
        emitter->Update(deltaTime);
    }
    game.particles.erase(
        std::remove_if(game.particles.begin(), game.particles.end(),
                       [](const auto &emitter) { return emitter->GetLiveCount() == 0; }),
        game.particles.end());
    if (game.audioIsNull) {
        game.audio->Mix(800); // 1/60 s at 48 kHz keeps null-mixer voices finishing
    }
    game.audio->CollectFinished();
    game.HashTick();
    ++game.tick;

    if (game.victoryTicks >= 0) {
        ++game.victoryTicks;
        if (game.options.exitAfterVictoryTicks >= 0 &&
            game.victoryTicks >= game.options.exitAfterVictoryTicks) {
            if (game.options.loopReplay && game.options.replay != nullptr) {
                // Soak: restart the whole run from the title with fresh stats.
                const int restarts = game.stats.restarts + 1;
                game.lastRunHash = game.hash.value;
                game.stack.Clear();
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

void Game::Update(float deltaTime) {
    Impl &game = *m_Impl;
    (void)deltaTime;
    if (game.quit) {
        return;
    }
}

void Game::Render(std::size_t framebufferWidth, std::size_t framebufferHeight, float alpha) {
    Impl &game = *m_Impl;
    if (!game.Rendering() || game.shutdown) {
        return;
    }
    const int width = static_cast<int>(framebufferWidth);
    const int height = static_cast<int>(framebufferHeight);
    game.worldCamera.SetWindowSize(width, height);
    game.backdropCamera.SetWindowSize(width, height);
    game.uiCamera.SetWindowSize(width, height);
    game.renderAlpha = std::clamp(alpha, 0.0f, 1.0f);
    // Black letterbox bars, then the view area in the scene colour.
    game.device->SetViewport(0, 0, width, height);
    game.device->Clear({0.0f, 0.0f, 0.0f, 1.0f});
    const Render2D::Viewport view = game.uiCamera.ComputeViewport();
    game.device->SetScissor(true, view.x, view.y, view.width, view.height);
    game.device->Clear(game.level ? kSky : kNight);
    game.device->SetScissor(false, 0, 0, 0, 0);
    game.stack.Render();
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
    // Pausing on focus loss changes the simulation, so it goes through the
    // recorded input (see FixedUpdate); a replay reproduces the recorded tap
    // instead of reacting to its own window focus.
    if (!focused && game.options.pauseOnFocusLoss && game.options.replay == nullptr) {
        game.focusPausePending = true;
    }
}

ResourceReport Game::Shutdown() {
    Impl &game = *m_Impl;
    if (game.shutdown) {
        return {};
    }
    game.shutdown = true;
    game.stack.Clear();
    try {
        game.stack.ApplyPending();
    } catch (const std::exception &exception) {
        Log::Error("[platformer] state shutdown failed: ", exception.what());
    }
    game.UnloadLevel();
    game.particles.clear();
    ResourceReport report;
    if (game.audio) {
        game.audio->Shutdown();
        report.liveVoices = game.audio->GetLiveVoiceCount();
        game.audio.reset();
    }
    if (game.assets) {
        if (game.hasSprites) {
            game.assets->Release(game.sprites);
            game.hasSprites = false;
        }
        for (auto &sound : game.sounds) {
            game.assets->Release(sound.second);
        }
        game.sounds.clear();
        report.liveAssets = game.assets->GetLiveAssetCount();
        game.assets->Shutdown();
        game.assets.reset();
    }
    game.ui.Destroy();
    game.text.Destroy();
    game.debugDraw.Destroy();
    game.batch.Destroy();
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

int Game::GetLevelIndex() const noexcept { return m_Impl->level ? m_Impl->level->index : -1; }

PlayerView Game::GetPlayer() const {
    PlayerView view;
    const Level *lv = m_Impl->level.get();
    if (lv == nullptr) {
        return view;
    }
    view.present = true;
    view.alive = lv->deathTicks == 0;
    view.bounds = lv->PlayerBounds();
    view.velocity = lv->controller->GetVelocity();
    view.grounded = lv->controller->IsGrounded();
    return view;
}

std::vector<EnemyView> Game::GetEnemies() const {
    std::vector<EnemyView> enemies;
    if (const Level *lv = m_Impl->level.get()) {
        for (const Enemy &enemy : lv->enemies) {
            EnemyView view;
            view.alive = enemy.alive;
            if (const Physics2D::Collider *collider = lv->world.Get(enemy.body)) {
                view.bounds = collider->bounds;
            }
            enemies.push_back(view);
        }
    }
    return enemies;
}

std::vector<Rect> Game::GetHazards() const {
    std::vector<Rect> hazards;
    if (const Level *lv = m_Impl->level.get()) {
        for (const Marker &marker : lv->markers) {
            if (marker.kind == Marker::Kind::Hazard) {
                hazards.push_back(marker.bounds);
            }
        }
    }
    return hazards;
}

const Physics2D::World *Game::GetWorld() const noexcept {
    return m_Impl->level ? &m_Impl->level->world : nullptr;
}

std::string Game::GetCheckpointId() const {
    return m_Impl->level ? m_Impl->level->checkpoints.GetId() : std::string();
}

bool Game::IsRebinding() const noexcept {
    return m_Impl->actions.GetRebindStatus() == ActionMap::RebindStatus::Listening;
}

const GameStats &Game::GetStats() const noexcept { return m_Impl->stats; }
std::uint64_t Game::GetTick() const noexcept { return m_Impl->tick; }
std::uint64_t Game::GetHash() const noexcept { return m_Impl->hash.value; }
std::uint64_t Game::GetLastRunHash() const noexcept { return m_Impl->lastRunHash; }
const ActionFrame &Game::GetLastTickInput() const noexcept { return m_Impl->input; }
const ActionRecording &Game::GetRecording() const noexcept { return m_Impl->recording; }
ActionMap &Game::GetActions() noexcept { return m_Impl->actions; }
std::filesystem::path Game::GetSavePath() const { return m_Impl->SavePath(); }
std::filesystem::path Game::GetBindingsPath() const { return m_Impl->BindingsPath(); }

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

Render::RenderDevice *Game::GetDevice() noexcept { return m_Impl->device; }
Assets::AssetManager *Game::GetAssets() noexcept { return m_Impl->assets.get(); }
Scene::Scene *Game::GetScene() noexcept { return m_Impl->level ? &m_Impl->level->scene : nullptr; }

std::vector<Assets::AssetHandle<Assets::TextureAsset>> Game::GetTextures() const {
    std::vector<Assets::AssetHandle<Assets::TextureAsset>> textures;
    if (m_Impl->hasSprites) {
        textures.push_back(m_Impl->sprites);
    }
    if (m_Impl->level && m_Impl->level->hasTileset) {
        textures.push_back(m_Impl->level->tileset);
    }
    return textures;
}

void Game::SetShowColliders(bool show) noexcept { m_Impl->showColliders = show; }

bool Game::ReadFramebuffer(int width, int height, std::vector<unsigned char> &rgba) const {
    return m_Impl->device != nullptr && m_Impl->device->ReadPixels(0, 0, width, height, rgba);
}

std::size_t Game::GetLiveParticleCount() const {
    std::size_t count = 0;
    for (const auto &emitter : m_Impl->particles) {
        count += emitter->GetLiveCount();
    }
    return count;
}

} // namespace Platformer
