// LanternGame.hpp
//
// P18: "Lantern Yard", the 3D vertical slice (Release Gate B). A third-person
// character lights three lanterns in a walled courtyard: one in the open, one
// on a stepped platform, and one behind a gate that unlocks when a crate is
// pushed onto a pressure plate. With all three lit, the exit opens.
//
// The game is a library (Scene3DCore) so the same code runs in the windowed
// sample, in headless fake-platform playthrough tests (render = false: no GL
// objects, identical simulation) and in the tutorial. Subsystems exercised:
// glTF skinned character + SkeletalStateMachine, Jolt character controller,
// dynamic/kinematic bodies and overlap triggers, Renderer3D lighting and
// cascaded shadows, spatial audio, UI::Canvas menus/HUD, GameStateStack,
// checksummed saves, ActionMap rebinding-ready input and deterministic
// ActionRecording replays.
//
// Simulation runs only in FixedUpdate (1/60 s). The level is a scene JSON
// asset (scene3d/level.scene.json) whose entities are Tag + Transform3D; the
// tag is the kind ("wall", "crate", "lantern:A", ...), see docs/tutorial-3d.md.
#pragma once

#include "Engine/Input/ActionMap.hpp"
#include "Engine/Input/ActionRecording.hpp"
#include "Engine/Math/Vec3.hpp"

#include <array>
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
namespace Render {
class RenderDevice;
}
namespace Render3D {
struct FrameStatistics;
}
namespace Scene {
class Scene;
}
namespace Assets {
class AssetManager;
class TextAsset;
template <typename T> class AssetHandle;
} // namespace Assets
} // namespace Engine

namespace Lantern {

enum Action : Engine::ActionId {
    MoveX = 0,
    MoveY,
    Turn,
    Jump,
    Run,
    Pause,
    UiUp,
    UiDown,
    UiConfirm,
    UiBack,
    ActionCount
};

constexpr std::size_t kLanternCount = 3;

struct GameOptions {
    std::filesystem::path assetRoot;                 // empty: AssetManager::ResolveRoot()
    std::filesystem::path saveDirectory;             // empty: per-user data directory
    bool render = true;                              // false: no GPU resources (headless tests)
    bool nullAudio = false;                          // null mixer (deterministic, no device)
    bool pauseOnFocusLoss = true;                    // live mode only; never during replays
    const Engine::ActionRecording *replay = nullptr; // drive input from a recording
    bool record = false;                             // keep every consumed frame
    bool loopReplay = false;                         // restart after a replayed victory
    int exitAfterVictoryTicks = -1;                  // >= 0: quit this long after victory
};

struct GameStats {
    int lanternsLit = 0;
    bool gateOpened = false;
    int jumps = 0;
    int respawns = 0;
    int saves = 0;
    bool victory = false;
    int restarts = 0;
    std::uint64_t victoryTick = 0;
};

struct PlayerView {
    bool present = false;
    Engine::Vec3 position; // feet
    float yaw = 0.0f;      // radians, 0 faces +Z
    bool grounded = false;
    float speed = 0.0f;
    std::string animation; // "idle", "walk" or "run"
};

struct ResourceReport {
    std::uint64_t liveAssets = 0;
    std::uint64_t liveVoices = 0;
    std::uint64_t liveEntities = 0;
    std::uint64_t liveBodies = 0;
    std::uint64_t liveRenderResources = 0;
};

class Game {
  public:
    static constexpr float kFixedStep = 1.0f / 60.0f;

    explicit Game(GameOptions options);
    ~Game();
    Game(const Game &) = delete;
    Game &operator=(const Game &) = delete;

    void Initialize(Engine::Window &window);
    void ProcessInput(Engine::InputSystem &input);
    void FixedUpdate(float deltaTime);
    void Update(float deltaTime);
    void Render(std::size_t framebufferWidth, std::size_t framebufferHeight, float alpha);
    void OnWindowEvent(const Engine::WindowEvent &event);
    // Releases every asset, voice, body and GPU object; returns what is still
    // alive afterwards (all zero when nothing leaked). Idempotent.
    ResourceReport Shutdown();

    bool WantsQuit() const noexcept;
    void RequestQuit() noexcept;

    // Queries (tests, autopilot, HUD).
    std::string GetStateName() const;
    PlayerView GetPlayer() const;
    std::array<bool, kLanternCount> GetLanterns() const;
    Engine::Vec3 GetLanternPosition(std::size_t index) const;
    Engine::Vec3 GetExitPosition() const;
    bool IsGateOpen() const noexcept;
    bool IsExitOpen() const noexcept;
    Engine::Vec3 GetPuzzleCratePosition() const;
    Engine::Vec3 GetPlatePosition() const;
    std::size_t GetPropCount() const noexcept; // dynamic bodies
    float GetCameraYaw() const noexcept;
    const GameStats &GetStats() const noexcept;
    std::uint64_t GetTick() const noexcept;
    std::uint64_t GetHash() const noexcept;
    std::uint64_t GetLastRunHash() const noexcept;
    const Engine::ActionFrame &GetLastTickInput() const noexcept;
    const Engine::ActionRecording &GetRecording() const noexcept;
    Engine::ActionMap &GetActions() noexcept;
    std::filesystem::path GetSavePath() const;
    ResourceReport GetResources() const;
    // Statistics of the last 3D frame (null before the first rendered frame).
    const Engine::Render3D::FrameStatistics *GetRenderStatistics() const noexcept;
    // Reads the default framebuffer (bottom-up RGBA8) after Render().
    bool ReadFramebuffer(int width, int height, std::vector<unsigned char> &rgba) const;

    // Developer hooks (DevUI builds; never used by replays).
    Engine::Render::RenderDevice *GetDevice() noexcept;
    Engine::Assets::AssetManager *GetAssets() noexcept;
    Engine::Scene::Scene *GetLevelDefinition() noexcept; // the editable level scene
    Engine::Assets::AssetHandle<Engine::Assets::TextAsset> GetLevelSource() const;
    // Rebuilds the level from new JSON, keeping progress (lit lanterns, gate,
    // player position). Invalid JSON leaves the level untouched.
    bool ReloadLevel(const std::string &json, std::string &error);
    // Writes the definition scene back to the level file (atomic).
    bool SaveLevelDefinition(std::string &error);
    void SetShowColliders(bool show) noexcept;

    struct Impl;

  private:
    std::unique_ptr<Impl> m_Impl;
};

std::string HashToHex(std::uint64_t hash);

} // namespace Lantern
