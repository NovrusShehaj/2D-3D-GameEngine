// PlatformerGame.hpp
//
// P13: "Lumen Leap", the Gate A 2D vertical slice. The game is a library so
// the same code runs in the interactive sample (main.cpp), the deterministic
// fake-platform playthrough test, and the packaged build.
//
// Engine systems exercised: Application hooks (ProcessInput/FixedUpdate/
// Update/Render), ActionMap + ActionLatch + ActionRecording, GameStateStack,
// UI::Canvas/UIRenderer, Animation state machines, Physics2D world triggers and
// queries, Gameplay::CharacterController, CameraFollow, SaveFile/WriteFileAtomic
// and CheckpointTracker, Scene entities/components, Tiled levels through
// AssetManager, TilemapRenderer/SpriteBatch/TextRenderer, ParticleEmitter, and
// AudioSystem buses.
//
// Determinism: the simulation advances only in FixedUpdate and reads only the
// ActionFrame consumed for that tick (live latch or replay). Rendering, audio,
// particles, and wall-clock time never feed back into it, so a recording
// reproduces the same per-tick hash at any render rate.
//
// ENG-P1-008 (F11): losing focus during play pauses the game through the
// input stream: the next tick's ActionFrame carries a Pause tap, so the pause
// is recorded and a replay pauses on the same tick. Recordings carry
// `meta simulation <kSimulationVersion>`; a replay made with another version
// is reported, because its per-tick hash is expected to differ.
#pragma once

#include "Engine/Input/ActionMap.hpp"
#include "Engine/Input/ActionRecording.hpp"
#include "Engine/Math/Rect.hpp"
#include "Engine/Math/Vec2.hpp"

#include <cstddef>
#include <cstdint>
#include <filesystem>
#include <memory>
#include <string>
#include <vector>

namespace Engine {
class InputSystem;
class Window;
struct WindowEvent;
namespace Physics2D {
class World;
}
namespace Render {
class RenderDevice;
}
namespace Scene {
class Scene;
}
namespace Assets {
class AssetManager;
class TextureAsset;
template <typename T> class AssetHandle;
} // namespace Assets
} // namespace Engine

namespace Platformer {

// Action ids, registered in this order by the game.
enum Action : Engine::ActionId {
    Move = 0,
    Jump,
    Down,
    Pause,
    UiUp,
    UiDown,
    UiConfirm,
    UiBack,
    ActionCount
};

struct GameOptions {
    std::filesystem::path assetRoot;                 // empty: AssetManager::ResolveRoot()
    std::filesystem::path saveDirectory;             // empty: DefaultSaveDirectory("LumenLeap")
    bool render = true;                              // false: no GPU resources (headless tests)
    bool nullAudio = false;                          // null mixer (deterministic, no device)
    bool pauseOnFocusLoss = true;                    // live mode only; never during replays
    const Engine::ActionRecording *replay = nullptr; // per-tick input when set
    bool record = false;                             // keep every consumed frame
    int exitAfterVictoryTicks = -1; // >= 0: WantsQuit() this many ticks after victory
    bool loopReplay = false;        // restart from the title when a replay ends in victory
};

struct GameStats {
    int coins = 0;          // collected, all levels
    int coinsAvailable = 0; // in levels entered so far
    int deaths = 0;
    int stomps = 0;
    int checkpoints = 0; // activations
    int levelsCompleted = 0;
    int saves = 0;    // successful save-file writes
    int restarts = 0; // loopReplay restarts
    bool victory = false;
};

struct PlayerView {
    bool present = false; // a level is loaded
    bool alive = false;
    Engine::Rect bounds;
    Engine::Vec2 velocity;
    bool grounded = false;
};

struct EnemyView {
    Engine::Rect bounds;
    bool alive = false;
};

struct ResourceReport {
    std::uint64_t liveAssets = 0;
    std::uint64_t liveVoices = 0;
    std::uint64_t liveEntities = 0;
    std::uint64_t liveBodies = 0;
    std::uint64_t liveRenderResources = 0;
};

// Bumped whenever engine or game changes alter the per-tick simulation of the
// same inputs (v2: ENG-P1-003/004 contact and one-way rules, ENG-P1-009
// buffered/tapped jump release). Version 1 recordings have no `simulation`
// metadata.
inline constexpr int kSimulationVersion = 2;

class Game {
  public:
    static constexpr int kLevelCount = 2;
    static constexpr float kFixedStep = 1.0f / 60.0f;

    explicit Game(GameOptions options);
    ~Game();

    Game(const Game &) = delete;
    Game &operator=(const Game &) = delete;

    // Application::Initialize: loads content, bindings, audio, and (with
    // render=true and a GL context) GPU resources. Throws on missing content.
    void Initialize(Engine::Window &window);
    void ProcessInput(Engine::InputSystem &input);
    void FixedUpdate(float deltaTime);
    void Update(float deltaTime);
    void Render(std::size_t framebufferWidth, std::size_t framebufferHeight, float alpha);
    void OnWindowEvent(const Engine::WindowEvent &event);
    // Releases every resource; returns the counters observed just before the
    // asset cache, audio, and render device were destroyed. Idempotent.
    ResourceReport Shutdown();

    bool WantsQuit() const noexcept;
    void RequestQuit() noexcept;

    // Introspection (tests, autopilot, diagnostics). Read-only.
    std::string GetStateName() const;
    int GetLevelIndex() const noexcept;
    PlayerView GetPlayer() const;
    std::vector<EnemyView> GetEnemies() const;
    std::vector<Engine::Rect> GetHazards() const;
    const Engine::Physics2D::World *GetWorld() const noexcept;
    std::string GetCheckpointId() const;
    bool IsRebinding() const noexcept;
    const GameStats &GetStats() const noexcept;
    std::uint64_t GetTick() const noexcept;
    std::uint64_t GetHash() const noexcept;
    // With loopReplay: the hash of the most recently completed run.
    std::uint64_t GetLastRunHash() const noexcept;
    const Engine::ActionFrame &GetLastTickInput() const noexcept;
    const Engine::ActionRecording &GetRecording() const noexcept;
    Engine::ActionMap &GetActions() noexcept;
    std::filesystem::path GetSavePath() const;
    std::filesystem::path GetBindingsPath() const;
    ResourceReport GetResources() const;
    std::size_t GetLiveParticleCount() const;
    // P19 developer-tool hooks (used by the optional DevUI build of the sample;
    // they never change simulation results unless the scene is edited).
    Engine::Render::RenderDevice *GetDevice() noexcept;
    Engine::Assets::AssetManager *GetAssets() noexcept;
    Engine::Scene::Scene *GetScene() noexcept; // current level, or null
    std::vector<Engine::Assets::AssetHandle<Engine::Assets::TextureAsset>> GetTextures() const;
    void SetShowColliders(bool show) noexcept;

    // Reads the default framebuffer (bottom-up RGBA8) after Render(); false
    // when rendering is disabled.
    bool ReadFramebuffer(int width, int height, std::vector<unsigned char> &rgba) const;

    // Implementation detail shared with the state classes in PlatformerGame.cpp.
    struct Impl;

  private:
    std::unique_ptr<Impl> m_Impl;
};

// Stable hex text for hashes in recordings and logs.
std::string HashToHex(std::uint64_t hash);

} // namespace Platformer
