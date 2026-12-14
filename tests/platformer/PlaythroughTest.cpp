// PlaythroughTest.cpp
//
// P13 / Release Gate A8: deterministic playthrough of both Lumen Leap levels
// through the fake platform. Every check runs the shipped game library
// (PlatformerCore) inside a real Engine::Application whose GLFW calls are the
// deterministic test double.
//
//   PlatformerPlaythrough                     run every check (CTest)
//   PlatformerPlaythrough --soak-minutes M    loop the replay for M simulated minutes
//   PlatformerPlaythrough --record REC KEYS   regenerate the recording with the autopilot
//
// The recording was produced by --record: a scripted autopilot (not a human)
// presses keys through the fake platform; the game records the ActionFrame it
// consumed each tick (REC, bundled as assets/platformer/demo.rec), and the tool
// records the raw key events (KEYS, tests/platformer/playthrough.keys).
#include "PlatformerGame.hpp"

#include "Engine/Core/Application.hpp"
#include "Engine/Gameplay/SaveGame.hpp"
#include "Engine/Memory/Memory.hpp"
#include "Engine/Physics2D/World.hpp"
#include "Engine/Tests/FakePlatform.hpp"

#include <GLFW/glfw3.h>

#include <chrono>
#include <cmath>
#include <cstdint>
#include <cstdlib>
#include <filesystem>
#include <fstream>
#include <functional>
#include <iostream>
#include <map>
#include <set>
#include <sstream>
#include <string>
#include <vector>

namespace {

int g_Failures = 0;

#define EXPECT(condition)                                                                          \
    do {                                                                                           \
        if (!(condition)) {                                                                        \
            ++g_Failures;                                                                          \
            std::cerr << "  FAIL " << __FILE__ << ':' << __LINE__ << ": " #condition "\n";         \
        }                                                                                          \
    } while (false)

const std::filesystem::path kAssetRoot = PLATFORMER_ASSET_ROOT;
const std::filesystem::path kRecordingPath = kAssetRoot / "platformer" / "demo.rec";
const std::filesystem::path kKeyScriptPath =
    std::filesystem::path(PLATFORMER_TEST_DATA) / "playthrough.keys";

std::filesystem::path FreshDirectory(const std::string &name) {
    const auto stamp = std::chrono::steady_clock::now().time_since_epoch().count();
    const auto path = std::filesystem::temp_directory_path() /
                      ("lumen-leap-" + name + "-" + std::to_string(static_cast<long long>(stamp)));
    std::filesystem::remove_all(path);
    std::filesystem::create_directories(path);
    return path;
}

// ---------------------------------------------------------------------------
// Key script: raw platform key events per frame.
// ---------------------------------------------------------------------------

struct KeyEvent {
    std::uint64_t frame = 0;
    int key = 0;
    int action = 0;
};

std::string SerializeKeys(const std::vector<KeyEvent> &events) {
    std::ostringstream out;
    out << "GameEngine.KeyScript 1\n";
    for (const KeyEvent &event : events) {
        out << event.frame << ' ' << event.key << ' ' << event.action << '\n';
    }
    out << "end\n";
    return out.str();
}

bool ParseKeys(const std::string &text, std::vector<KeyEvent> &events, std::string &error) {
    std::istringstream in(text);
    std::string header;
    std::getline(in, header);
    if (header != "GameEngine.KeyScript 1") {
        error = "key script header missing";
        return false;
    }
    std::string line;
    bool ended = false;
    while (std::getline(in, line)) {
        if (line == "end") {
            ended = true;
            break;
        }
        std::istringstream fields(line);
        KeyEvent event;
        if (!(fields >> event.frame >> event.key >> event.action) ||
            (event.action != GLFW_PRESS && event.action != GLFW_RELEASE)) {
            error = "bad key script line: " + line;
            return false;
        }
        events.push_back(event);
    }
    if (!ended) {
        error = "key script truncated";
    }
    return ended;
}

// ---------------------------------------------------------------------------
// Harness application
// ---------------------------------------------------------------------------

Engine::Config HeadlessConfig() {
    Engine::Config config;
    config.createOpenGLContext = false; // no GL: Render() is never called
    config.fixedUpdateRate = 60.0;
    return config;
}

class Harness final : public Engine::Application {
  public:
    explicit Harness(Platformer::GameOptions options)
        : Application(HeadlessConfig()), game(std::move(options)) {}

    void Initialize() override { game.Initialize(GetWindow()); }
    void ProcessInput(float) override {
        game.ProcessInput(GetInputSystem());
        ++frames;
        ticksThisFrame = 0;
    }
    void FixedUpdate(float dt) override {
        game.FixedUpdate(dt);
        if (++ticksThisFrame > 1) {
            ++multiTickFrames;
        }
        if (onTick) {
            onTick(*this);
        }
    }
    void Update(float) override {
        if (game.WantsQuit() || (frameLimit > 0 && frames >= frameLimit)) {
            Close();
        }
    }
    void Shutdown() override { final = game.Shutdown(); }
    // ENG-P1-008: deliver window events (focus) exactly as the shipped sample does.
    void OnWindowEvent(const Engine::WindowEvent &event) override { game.OnWindowEvent(event); }

    Platformer::Game game;
    Platformer::ResourceReport final;
    std::function<void(Harness &)> onTick;
    std::uint64_t frames = 0;
    std::uint64_t frameLimit = 0;
    int ticksThisFrame = 0;
    std::uint64_t multiTickFrames = 0;
};

Platformer::GameOptions BaseOptions(const std::filesystem::path &saves) {
    Platformer::GameOptions options;
    options.assetRoot = kAssetRoot;
    options.saveDirectory = saves;
    options.render = false;
    options.nullAudio = true;
    options.pauseOnFocusLoss = false;
    return options;
}

void UseLockstepClock() {
    Fake::Reset();
    // float(1/60) rounds above 1/60, so the accumulator runs exactly one tick
    // per frame for the whole playthrough (verified below).
    Fake::step = 1.0 / 60.0;
}

// ---------------------------------------------------------------------------
// Autopilot (used only to generate the recording)
// ---------------------------------------------------------------------------

class Autopilot {
  public:
    explicit Autopilot(Harness &app) : m_App(app) {}

    void Frame(std::uint64_t frame) {
        m_Frame = frame;
        const Platformer::Game &game = m_App.game;
        const std::string state = game.GetStateName();
        if (state != m_State) {
            m_State = state;
            m_StateFrames = 0;
        }
        ++m_StateFrames;
        if (state == "title") {
            Set(GLFW_KEY_RIGHT, false);
            Set(GLFW_KEY_Z, false);
            if (m_StateFrames == 20) {
                Tap(GLFW_KEY_ENTER);
            }
        } else if (state == "pause") {
            if (m_StateFrames == 40) {
                Tap(GLFW_KEY_ENTER); // RESUME is focused
            }
        } else if (state == "play") {
            Play();
        } else {
            Set(GLFW_KEY_Z, false);
        }
    }

    const std::vector<KeyEvent> &Events() const { return m_Events; }

  private:
    void Set(int key, bool down) {
        const bool held = m_Held.count(key) != 0;
        if (held == down) {
            return;
        }
        Emit(key, down ? GLFW_PRESS : GLFW_RELEASE);
    }
    void Tap(int key) {
        Set(key, false);
        Emit(key, GLFW_PRESS);
        Emit(key, GLFW_RELEASE);
    }
    void Emit(int key, int action) {
        if (action == GLFW_PRESS) {
            m_Held.insert(key);
        } else {
            m_Held.erase(key);
        }
        m_Events.push_back({m_Frame, key, action});
        Fake::Key(m_App.GetWindow(), key, action);
    }

    bool NeedJump(const Platformer::PlayerView &player, bool allowGaps) const {
        const Engine::Physics2D::World *world = m_App.game.GetWorld();
        if (world == nullptr) {
            return false;
        }
        const Engine::Physics2D::Filter solid{2u, 1u};
        const Engine::Rect box = player.bounds;
        if (world->BoxCast(box, {20.0f, 0.0f}, solid).body != 0) {
            return true; // wall or step ahead
        }
        const Engine::Physics2D::Hit ground =
            world->RayCast({box.Right() + 8.0f, box.Bottom() - 1.0f}, {0.0f, 96.0f}, solid);
        if (allowGaps && ground.body == 0) {
            return true; // gap ahead
        }
        for (const Platformer::EnemyView &enemy : m_App.game.GetEnemies()) {
            const float ahead = enemy.bounds.x - box.Right();
            if (enemy.alive && ahead >= -2.0f && ahead <= 40.0f &&
                std::fabs(enemy.bounds.Bottom() - box.Bottom()) < 12.0f) {
                return true;
            }
        }
        for (const Engine::Rect &hazard : m_App.game.GetHazards()) {
            const float ahead = hazard.x - box.Right();
            if (ahead >= -4.0f && ahead <= 30.0f && hazard.y < box.Bottom() + 4.0f &&
                hazard.Bottom() > box.y) {
                return true;
            }
        }
        return false;
    }

    void Play() {
        const Platformer::Game &game = m_App.game;
        const Platformer::PlayerView player = game.GetPlayer();
        const int level = game.GetLevelIndex();
        Set(GLFW_KEY_RIGHT, true);
        if (!player.present) {
            return;
        }
        // Scripted beats: pause once in level 1, and fall into the pit after
        // the checkpoint once so the respawn path is part of the recording.
        if (level == 0 && !m_Paused && player.bounds.x > 400.0f && player.grounded) {
            m_Paused = true;
            Tap(GLFW_KEY_ESCAPE);
            return;
        }
        if (game.GetStats().deaths > m_DeathsSeen) {
            m_DeathsSeen = game.GetStats().deaths;
            m_DiedOnPurpose = m_DiedOnPurpose || level == 0;
        }
        const bool allowGaps = !(level == 0 && !game.GetCheckpointId().empty() && !m_DiedOnPurpose);
        const bool want = player.alive && player.grounded && NeedJump(player, allowGaps);
        if (m_Held.count(GLFW_KEY_Z) != 0) {
            ++m_JumpTicks;
            const bool landed = player.grounded && m_JumpTicks > 2;
            if (landed && want) {
                Set(GLFW_KEY_Z, false); // release and re-press inside one frame
                Set(GLFW_KEY_Z, true);
                m_JumpTicks = 0;
            } else if ((player.velocity.y >= 0.0f && m_JumpTicks > 2) || m_JumpTicks > 24) {
                Set(GLFW_KEY_Z, false); // short hop: release at the apex
            }
            return;
        }
        if (want) {
            Set(GLFW_KEY_Z, true);
            m_JumpTicks = 0;
        }
    }

    Harness &m_App;
    std::uint64_t m_Frame = 0;
    std::set<int> m_Held;
    std::vector<KeyEvent> m_Events;
    std::string m_State;
    int m_StateFrames = 0;
    int m_JumpTicks = 0;
    int m_DeathsSeen = 0;
    bool m_Paused = false;
    bool m_DiedOnPurpose = false;
};

int Record(const std::filesystem::path &recordingPath, const std::filesystem::path &keysPath) {
    UseLockstepClock();
    const auto saves = FreshDirectory("record");
    Platformer::GameOptions options = BaseOptions(saves);
    options.record = true;
    options.exitAfterVictoryTicks = 60;
    std::uint64_t frame = 0;
    std::string transcript;
    {
        Harness app(options);
        app.frameLimit = 60u * 60u * 6u; // six minutes of frames: the autopilot must finish
        Autopilot pilot(app);
        Fake::poll = [&] { pilot.Frame(frame++); };
        std::string lastState;
        int lastDeaths = 0;
        const bool trace = std::getenv("PLAYTHROUGH_TRACE") != nullptr;
        Platformer::PlayerView lastAlive;
        app.onTick = [&](Harness &harness) {
            const Platformer::PlayerView player = harness.game.GetPlayer();
            if (player.alive) {
                lastAlive = player;
            }
            if (trace && harness.game.GetStats().deaths != lastDeaths) {
                lastDeaths = harness.game.GetStats().deaths;
                if (lastDeaths <= 12) {
                    std::cout << "death " << lastDeaths << " level "
                              << harness.game.GetLevelIndex() + 1 << " at x=" << lastAlive.bounds.x
                              << " (tile " << static_cast<int>(lastAlive.bounds.x / 16.0f)
                              << ") y=" << lastAlive.bounds.y << " vx=" << lastAlive.velocity.x
                              << " vy=" << lastAlive.velocity.y << '\n';
                }
            }
            const std::string state = harness.game.GetStateName();
            if (state != lastState) {
                transcript += "tick " + std::to_string(harness.game.GetTick()) + " -> " + state +
                              " (level " + std::to_string(harness.game.GetLevelIndex() + 1) + ")\n";
                lastState = state;
            }
        };
        app.Run();
        Fake::Reset();
        const Platformer::GameStats &stats = app.game.GetStats();
        std::cout << transcript;
        std::cout << "autopilot: ticks=" << app.game.GetTick() << " victory=" << stats.victory
                  << " coins=" << stats.coins << "/" << stats.coinsAvailable
                  << " deaths=" << stats.deaths << " stomps=" << stats.stomps
                  << " checkpoints=" << stats.checkpoints << '\n';
        if (!stats.victory || app.multiTickFrames != 0) {
            std::cerr << "autopilot did not finish both levels in lockstep\n";
            return 1;
        }
        Engine::ActionRecording recording = app.game.GetRecording();
        recording.SetMetadata("source", "PlatformerPlaythrough --record (scripted autopilot)");
        recording.SetMetadata("hash", Platformer::HashToHex(app.game.GetHash()));
        recording.SetMetadata("ticks", std::to_string(app.game.GetTick()));
        recording.SetMetadata("coins", std::to_string(stats.coins));
        recording.SetMetadata("deaths", std::to_string(stats.deaths));
        recording.SetMetadata("stomps", std::to_string(stats.stomps));
        recording.SetMetadata("checkpoints", std::to_string(stats.checkpoints));
        recording.SetMetadata("levels", std::to_string(stats.levelsCompleted));
        std::string error;
        if (!Engine::Gameplay::WriteFileAtomic(recordingPath, recording.Serialize(), error) ||
            !Engine::Gameplay::WriteFileAtomic(keysPath, SerializeKeys(pilot.Events()), error)) {
            std::cerr << error << '\n';
            return 1;
        }
        std::cout << "wrote " << recordingPath << " (" << recording.GetRunCount() << " runs) and "
                  << keysPath << " (" << pilot.Events().size() << " key events)\n";
    }
    std::filesystem::remove_all(saves);
    return 0;
}

// ---------------------------------------------------------------------------
// Checks
// ---------------------------------------------------------------------------

struct Fixture {
    Engine::ActionRecording recording;
    std::vector<KeyEvent> keys;
};

bool LoadFixture(Fixture &fixture) {
    std::string text;
    std::string error;
    if (!Engine::Gameplay::ReadFile(kRecordingPath, text, error) ||
        !fixture.recording.Deserialize(text, error)) {
        std::cerr << "FAIL: recording " << kRecordingPath << ": " << error << '\n';
        return false;
    }
    if (!Engine::Gameplay::ReadFile(kKeyScriptPath, text, error) ||
        !ParseKeys(text, fixture.keys, error)) {
        std::cerr << "FAIL: key script " << kKeyScriptPath << ": " << error << '\n';
        return false;
    }
    return true;
}

void ExpectStatsMatch(const Platformer::Game &game, const Engine::ActionRecording &recording) {
    EXPECT(recording.GetMetadata("simulation") == std::to_string(Platformer::kSimulationVersion));
    const Platformer::GameStats &stats = game.GetStats();
    EXPECT(stats.victory);
    EXPECT(stats.levelsCompleted == 2);
    EXPECT(std::to_string(stats.coins) == recording.GetMetadata("coins"));
    EXPECT(std::to_string(stats.deaths) == recording.GetMetadata("deaths"));
    EXPECT(std::to_string(stats.stomps) == recording.GetMetadata("stomps"));
    EXPECT(std::to_string(stats.checkpoints) == recording.GetMetadata("checkpoints"));
    EXPECT(std::to_string(game.GetTick()) == recording.GetMetadata("ticks"));
    EXPECT(Platformer::HashToHex(game.GetHash()) == recording.GetMetadata("hash"));
}

void ExpectNoResources(const Harness &app) {
    EXPECT(app.final.liveAssets == 0);
    EXPECT(app.final.liveVoices == 0);
    EXPECT(app.final.liveRenderResources == 0);
}

// A8: the raw key script drives keyboard events through the fake platform; the
// game must consume exactly the recorded ActionFrame on every tick.
void CheckKeyScriptPlaythrough(const Fixture &fixture) {
    std::cout << "[ RUN  ] key-script playthrough through the fake platform\n";
    UseLockstepClock();
    const auto saves = FreshDirectory("keys");
    Platformer::GameOptions options = BaseOptions(saves);
    options.exitAfterVictoryTicks = 60;
    std::uint64_t mismatches = 0;
    std::uint64_t firstMismatch = 0;
    std::set<std::string> states;
    std::size_t peakEntities = 0;
    {
        Harness app(options);
        app.frameLimit = fixture.recording.GetFrameCount() + 600;
        std::uint64_t frame = 0;
        std::size_t next = 0;
        Fake::poll = [&] {
            while (next < fixture.keys.size() && fixture.keys[next].frame == frame) {
                Fake::Key(app.GetWindow(), fixture.keys[next].key, fixture.keys[next].action);
                ++next;
            }
            ++frame;
        };
        app.onTick = [&](Harness &harness) {
            const std::uint64_t tick = harness.game.GetTick() - 1;
            Engine::ActionFrame expected;
            fixture.recording.GetFrame(static_cast<std::size_t>(tick), expected);
            if (harness.game.GetLastTickInput() != expected) {
                if (mismatches++ == 0) {
                    firstMismatch = tick;
                }
            }
            states.insert(harness.game.GetStateName());
            peakEntities =
                std::max<std::size_t>(peakEntities, harness.game.GetResources().liveEntities);
        };
        app.Run();
        Fake::Reset();
        if (mismatches != 0) {
            std::cerr << "  first input mismatch at tick " << firstMismatch << '\n';
        }
        EXPECT(mismatches == 0);
        EXPECT(app.multiTickFrames == 0);
        EXPECT(next == fixture.keys.size());
        ExpectStatsMatch(app.game, fixture.recording);
        for (const char *state : {"title", "play", "pause", "level-clear", "victory"}) {
            EXPECT(states.count(state) == 1);
        }
        EXPECT(peakEntities > 20);
        EXPECT(app.game.GetResources().liveEntities == 0);
        ExpectNoResources(app);
        std::cout << "  ticks=" << app.game.GetTick() << " frames=" << app.frames
                  << " coins=" << app.game.GetStats().coins
                  << " deaths=" << app.game.GetStats().deaths
                  << " hash=" << Platformer::HashToHex(app.game.GetHash()) << '\n';
    }
    EXPECT(Engine::Memory::GetLiveBackingCount() == 0);
    // Victory deletes the save; the bindings file was never written.
    EXPECT(!std::filesystem::exists(saves / "slot0.save"));
    std::filesystem::remove_all(saves);
}

// Gate A4-style check for the slice: the recording replayed per tick produces
// the identical simulation at 30, 60, 144, and 1000 rendered frames/second.
void CheckRenderRateIndependence(const Fixture &fixture) {
    for (const double fps : {30.0, 60.0, 144.0, 1000.0}) {
        std::cout << "[ RUN  ] direct replay at " << fps << " frames/s\n";
        Fake::Reset();
        Fake::step = 1.0 / fps;
        const auto saves = FreshDirectory("rate");
        Platformer::GameOptions options = BaseOptions(saves);
        options.replay = &fixture.recording;
        options.exitAfterVictoryTicks = 60;
        {
            Harness app(options);
            app.frameLimit = static_cast<std::uint64_t>(
                static_cast<double>(fixture.recording.GetFrameCount() + 600) * fps / 60.0 + 600.0);
            app.Run();
            Fake::Reset();
            ExpectStatsMatch(app.game, fixture.recording);
            ExpectNoResources(app);
            std::cout << "  frames=" << app.frames << " ticks=" << app.game.GetTick()
                      << " hash=" << Platformer::HashToHex(app.game.GetHash()) << '\n';
        }
        std::filesystem::remove_all(saves);
    }
}

// Saves: play until the level-2 checkpoint is saved, quit, then CONTINUE from
// the title restores the level, checkpoint, coins, and counters.
void CheckContinueFromSave(const Fixture &fixture) {
    std::cout << "[ RUN  ] continue from the level-2 checkpoint save\n";
    UseLockstepClock();
    const auto saves = FreshDirectory("continue");
    Platformer::GameOptions options = BaseOptions(saves);
    options.replay = &fixture.recording;
    std::string checkpoint;
    Engine::Vec2 respawn;
    int coins = 0;
    int deaths = 0;
    int available = 0; // ENG-P1-009: the uninterrupted run's denominator in level 2
    {
        Harness app(options);
        app.frameLimit = fixture.recording.GetFrameCount();
        app.onTick = [&](Harness &harness) {
            if (harness.game.GetLevelIndex() == 1 && !harness.game.GetCheckpointId().empty() &&
                checkpoint.empty()) {
                checkpoint = harness.game.GetCheckpointId();
                coins = harness.game.GetStats().coins;
                deaths = harness.game.GetStats().deaths;
                available = harness.game.GetStats().coinsAvailable;
                harness.game.RequestQuit();
            }
        };
        app.Run();
        Fake::Reset();
    }
    EXPECT(!checkpoint.empty());
    Engine::Gameplay::SaveData data;
    const auto read = Engine::Gameplay::SaveFile::Read(saves / "slot0.save", data);
    EXPECT(read.Ok() && !read.fromBackup);
    EXPECT(data.GetInt("level") == 1);
    EXPECT(data.GetString("checkpoint.id") == checkpoint);
    respawn = {static_cast<float>(data.GetNumber("checkpoint.x")),
               static_cast<float>(data.GetNumber("checkpoint.y"))};

    UseLockstepClock();
    Platformer::GameOptions live = BaseOptions(saves);
    {
        Harness app(live);
        app.frameLimit = 200;
        std::uint64_t frame = 0;
        Fake::poll = [&] {
            if (frame == 10) { // CONTINUE is enabled and focused
                Fake::Key(app.GetWindow(), GLFW_KEY_ENTER, GLFW_PRESS);
                Fake::Key(app.GetWindow(), GLFW_KEY_ENTER, GLFW_RELEASE);
            }
            ++frame;
        };
        bool checked = false;
        app.onTick = [&](Harness &harness) {
            if (!checked && harness.game.GetStateName() == "play") {
                checked = true;
                const Platformer::PlayerView player = harness.game.GetPlayer();
                EXPECT(harness.game.GetLevelIndex() == 1);
                EXPECT(harness.game.GetCheckpointId() == checkpoint);
                EXPECT(std::fabs(player.bounds.x - respawn.x) < 0.5f);
                EXPECT(std::fabs(player.bounds.y - respawn.y) < 3.0f);
                EXPECT(harness.game.GetStats().coins == coins);
                EXPECT(harness.game.GetStats().deaths == deaths);
                // ENG-P1-009 (F11): the continued run's HUD/victory denominator
                // equals the uninterrupted run's (level 1 + level 2 coins).
                EXPECT(available == 55);
                EXPECT(harness.game.GetStats().coinsAvailable == available);
                harness.game.RequestQuit();
            }
        };
        app.Run();
        Fake::Reset();
        EXPECT(checked);
        ExpectNoResources(app);
    }

    // ENG-P1-009: an older slot (the v1 field set written at the start of level
    // 2, before any checkpoint or coin mask existed in it) still continues
    // into level 2 with the same denominator.
    std::filesystem::remove_all(saves);
    std::filesystem::create_directories(saves);
    Engine::Gameplay::SaveData older;
    older.SetInt("schema", 1);
    older.SetInt("level", 1);
    older.SetInt("coins.banked", 21);
    older.SetInt("deaths", 2);
    older.SetInt("stomps", 1);
    older.SetInt("ticks", 1500);
    std::string error;
    EXPECT(Engine::Gameplay::SaveFile::Write(saves / "slot0.save", older, error));
    UseLockstepClock();
    {
        Harness app(BaseOptions(saves));
        app.frameLimit = 200;
        std::uint64_t frame = 0;
        Fake::poll = [&] {
            if (frame == 10) {
                Fake::Key(app.GetWindow(), GLFW_KEY_ENTER, GLFW_PRESS);
                Fake::Key(app.GetWindow(), GLFW_KEY_ENTER, GLFW_RELEASE);
            }
            ++frame;
        };
        bool checked = false;
        app.onTick = [&](Harness &harness) {
            if (!checked && harness.game.GetStateName() == "play") {
                checked = true;
                EXPECT(harness.game.GetLevelIndex() == 1);
                EXPECT(harness.game.GetCheckpointId().empty());
                EXPECT(harness.game.GetStats().coins == 21);
                EXPECT(harness.game.GetStats().deaths == 2);
                EXPECT(harness.game.GetStats().coinsAvailable == 55);
                harness.game.RequestQuit();
            }
        };
        app.Run();
        Fake::Reset();
        EXPECT(checked);
        ExpectNoResources(app);
    }
    std::filesystem::remove_all(saves);
}

// ENG-P1-008 (F11): losing focus during play pauses through the input stream,
// so a live session with a forced focus pause and its recording replay to the
// identical tick count and hash, and both visit the pause menu. Previously the
// pause was pushed from the window event outside any tick, the recording did
// not contain it, and the replay (which never pauses) diverged.
void CheckFocusPauseIsRecorded(const Fixture &fixture) {
    std::cout << "[ RUN  ] focus-loss pause is recorded and replays identically\n";
    UseLockstepClock();
    const auto saves = FreshDirectory("focus");
    Platformer::GameOptions options = BaseOptions(saves);
    options.record = true;
    options.pauseOnFocusLoss = true;
    Engine::ActionRecording recorded;
    std::uint64_t liveHash = 0;
    std::uint64_t liveTicks = 0;
    std::set<std::string> liveStates;
    std::uint64_t lostAt = 0;
    {
        Harness app(options);
        app.frameLimit = 900;
        std::uint64_t frame = 0;
        std::size_t next = 0;
        Fake::poll = [&] {
            while (next < fixture.keys.size() && fixture.keys[next].frame == frame) {
                Fake::Key(app.GetWindow(), fixture.keys[next].key, fixture.keys[next].action);
                ++next;
            }
            if (lostAt == 0 && frame >= 300 && app.game.GetStateName() == "play") {
                Fake::Focus(app.GetWindow(), 0);
                lostAt = frame;
            } else if (lostAt != 0 && frame == lostAt + 20) {
                Fake::Focus(app.GetWindow(), 1);
                Fake::Key(app.GetWindow(), GLFW_KEY_ESCAPE, GLFW_PRESS);
                Fake::Key(app.GetWindow(), GLFW_KEY_ESCAPE, GLFW_RELEASE);
            }
            ++frame;
        };
        app.onTick = [&](Harness &harness) { liveStates.insert(harness.game.GetStateName()); };
        app.Run();
        Fake::Reset();
        recorded = app.game.GetRecording();
        liveHash = app.game.GetHash();
        liveTicks = app.game.GetTick();
        ExpectNoResources(app);
    }
    EXPECT(lostAt != 0);
    EXPECT(liveStates.count("pause") == 1);
    EXPECT(recorded.GetMetadata("simulation") == std::to_string(Platformer::kSimulationVersion));
    EXPECT(recorded.GetFrameCount() == liveTicks);

    const auto replaySaves = FreshDirectory("focus-replay");
    UseLockstepClock();
    Platformer::GameOptions replay = BaseOptions(replaySaves);
    replay.replay = &recorded;
    std::set<std::string> replayStates;
    {
        Harness app(replay);
        app.frameLimit = liveTicks;
        app.onTick = [&](Harness &harness) { replayStates.insert(harness.game.GetStateName()); };
        app.Run();
        Fake::Reset();
        EXPECT(app.game.GetTick() == liveTicks);
        EXPECT(app.game.GetHash() == liveHash);
        EXPECT(replayStates.count("pause") == 1);
        ExpectNoResources(app);
        std::cout << "  focus_lost_frame=" << lostAt << " ticks=" << liveTicks
                  << " live_hash=" << Platformer::HashToHex(liveHash)
                  << " replay_hash=" << Platformer::HashToHex(app.game.GetHash()) << '\n';
    }
    std::filesystem::remove_all(saves);
    std::filesystem::remove_all(replaySaves);
}

// P12 rebinding round trip through menus driven by fake keyboard events:
// Title -> CONTROLS -> JUMP -> press K -> back (focus returns to NEW GAME) ->
// NEW GAME -> Space no longer jumps, K does. A second
// process-equivalent run loads the saved bindings file.
void CheckRebindingThroughMenus() {
    std::cout << "[ RUN  ] rebind jump through the controls menu\n";
    UseLockstepClock();
    const auto saves = FreshDirectory("rebind");
    bool jumped = false;
    bool spaceJumped = false;
    {
        Harness app(BaseOptions(saves));
        app.frameLimit = 400;
        std::uint64_t frame = 0;
        std::map<std::uint64_t, std::vector<std::pair<int, int>>> script = {
            {10, {{GLFW_KEY_DOWN, GLFW_PRESS}, {GLFW_KEY_DOWN, GLFW_RELEASE}}},   // -> CONTROLS
            {12, {{GLFW_KEY_ENTER, GLFW_PRESS}, {GLFW_KEY_ENTER, GLFW_RELEASE}}}, // open
            {16, {{GLFW_KEY_ENTER, GLFW_PRESS}, {GLFW_KEY_ENTER, GLFW_RELEASE}}}, // JUMP row
            {20, {{GLFW_KEY_K, GLFW_PRESS}}},                                     // capture K
            {22, {{GLFW_KEY_K, GLFW_RELEASE}}},
            {26, {{GLFW_KEY_ESCAPE, GLFW_PRESS}, {GLFW_KEY_ESCAPE, GLFW_RELEASE}}}, // back
            {32, {{GLFW_KEY_ENTER, GLFW_PRESS}, {GLFW_KEY_ENTER, GLFW_RELEASE}}},   // NEW GAME
            {60, {{GLFW_KEY_SPACE, GLFW_PRESS}}}, // old key: no longer jumps
            {64, {{GLFW_KEY_SPACE, GLFW_RELEASE}}},
            {80, {{GLFW_KEY_K, GLFW_PRESS}}}, // new key jumps
            {90, {{GLFW_KEY_K, GLFW_RELEASE}}},
        };
        Fake::poll = [&] {
            if (const auto found = script.find(frame); found != script.end()) {
                for (const auto &[key, action] : found->second) {
                    Fake::Key(app.GetWindow(), key, action);
                }
            }
            ++frame;
        };
        app.onTick = [&](Harness &harness) {
            const Platformer::PlayerView player = harness.game.GetPlayer();
            if (player.present && player.velocity.y < -100.0f) {
                if (frame >= 60 && frame < 80) {
                    spaceJumped = true;
                }
                if (frame >= 80) {
                    jumped = true;
                    harness.game.RequestQuit();
                }
            }
        };
        app.Run();
        Fake::Reset();
        EXPECT(!spaceJumped);
        EXPECT(jumped);
        const auto &bindings = app.game.GetActions().GetBindings(Platformer::Jump);
        EXPECT(!bindings.empty() && bindings[0] == Engine::InputBinding::FromKey(Engine::Key::K));
        ExpectNoResources(app);
    }
    std::string text;
    std::string error;
    EXPECT(Engine::Gameplay::ReadFile(saves / "bindings.json", text, error));
    EXPECT(text.find("\"code\": \"K\"") != std::string::npos);
    UseLockstepClock();
    {
        Harness reloaded(BaseOptions(saves));
        reloaded.frameLimit = 2;
        reloaded.Run();
        Fake::Reset();
        const auto &bindings = reloaded.game.GetActions().GetBindings(Platformer::Jump);
        EXPECT(!bindings.empty() && bindings[0] == Engine::InputBinding::FromKey(Engine::Key::K));
    }
    std::filesystem::remove_all(saves);
}

// A9 (simulated time): loop the recording from the title for `minutes` of game
// time. Live counters must be identical at the start of every loop.
void CheckSoak(const Fixture &fixture, double minutes) {
    std::cout << "[ RUN  ] soak for " << minutes << " simulated minutes\n";
    UseLockstepClock();
    const auto saves = FreshDirectory("soak");
    Platformer::GameOptions options = BaseOptions(saves);
    options.replay = &fixture.recording;
    options.loopReplay = true;
    options.exitAfterVictoryTicks = 60;
    const auto started = std::chrono::steady_clock::now();
    {
        Harness app(options);
        app.frameLimit = static_cast<std::uint64_t>(minutes * 60.0 * 60.0);
        int seenRestarts = 0;
        std::vector<Platformer::ResourceReport> samples;
        std::vector<std::uint64_t> hashes;
        app.onTick = [&](Harness &harness) {
            if (harness.game.GetStats().restarts != seenRestarts) {
                seenRestarts = harness.game.GetStats().restarts;
                samples.push_back(harness.game.GetResources());
                hashes.push_back(harness.game.GetLastRunHash());
            }
        };
        app.Run();
        Fake::Reset();
        EXPECT(seenRestarts >= 1);
        for (std::size_t i = 1; i < samples.size(); ++i) {
            EXPECT(samples[i].liveAssets == samples[0].liveAssets);
            EXPECT(samples[i].liveVoices == samples[0].liveVoices);
            EXPECT(samples[i].liveEntities == samples[0].liveEntities);
            EXPECT(samples[i].liveBodies == samples[0].liveBodies);
        }
        for (const std::uint64_t hash : hashes) {
            EXPECT(Platformer::HashToHex(hash) == fixture.recording.GetMetadata("hash"));
        }
        ExpectNoResources(app);
        const double wall =
            std::chrono::duration<double>(std::chrono::steady_clock::now() - started).count();
        std::cout << "  simulated_minutes=" << minutes << " loops=" << seenRestarts
                  << " frames=" << app.frames << " wall_seconds=" << wall
                  << " live_assets=" << (samples.empty() ? 0 : samples.back().liveAssets)
                  << " live_voices=" << (samples.empty() ? 0 : samples.back().liveVoices) << '\n';
    }
    EXPECT(Engine::Memory::GetLiveBackingCount() == 0);
    std::filesystem::remove_all(saves);
}

} // namespace

int main(int argc, char **argv) {
    try {
        if (argc == 4 && std::string(argv[1]) == "--record") {
            return Record(argv[2], argv[3]);
        }
        Fixture fixture;
        if (!LoadFixture(fixture)) {
            return 1;
        }
        if (argc == 3 && std::string(argv[1]) == "--soak-minutes") {
            CheckSoak(fixture, std::stod(argv[2]));
        } else if (argc == 1) {
            CheckKeyScriptPlaythrough(fixture);
            CheckRenderRateIndependence(fixture);
            CheckContinueFromSave(fixture);
            CheckFocusPauseIsRecorded(fixture);
            CheckRebindingThroughMenus();
            CheckSoak(fixture, 3.0);
        } else {
            std::cerr << "usage: PlatformerPlaythrough [--soak-minutes M | --record REC KEYS]\n";
            return 2;
        }
    } catch (const std::exception &exception) {
        std::cerr << "FAIL: unhandled exception: " << exception.what() << '\n';
        return 1;
    }
    if (g_Failures == 0) {
        std::cout << "platformer_playthrough=pass\n";
    }
    return g_Failures == 0 ? 0 : 1;
}
