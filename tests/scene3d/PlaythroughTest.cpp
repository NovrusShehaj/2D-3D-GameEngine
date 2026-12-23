// PlaythroughTest.cpp
//
// P18 / Release Gate B: deterministic playthrough of Lantern Yard (Scene3D)
// through the fake platform. Every check runs the shipped game library
// (Scene3DCore: real Jolt physics, real skeletal animation, null audio mixer)
// inside a real Engine::Application whose GLFW calls are the test double.
//
//   Scene3DPlaythrough                     run every check (CTest)
//   Scene3DPlaythrough --exact-hash        also compare the owner-host recorded metadata hash
//   Scene3DPlaythrough --soak-minutes M    loop the replay for M simulated minutes
//   Scene3DPlaythrough --record REC KEYS   regenerate the recording with the autopilot
//
// The recording was produced by --record: a scripted autopilot (not a human)
// presses keys through the fake platform; the game records the ActionFrame it
// consumed each tick (REC, bundled as assets/scene3d/demo.rec) and the tool
// records the raw key events (KEYS, tests/scene3d/playthrough.keys).
#include "LanternGame.hpp"

#include "Engine/Core/Application.hpp"
#include "Engine/Gameplay/SaveGame.hpp"
#include "Engine/Memory/Memory.hpp"
#include "Engine/Tests/FakePlatform.hpp"

#include <GLFW/glfw3.h>

#include <chrono>
#include <cmath>
#include <cstdint>
#include <cstdlib>
#include <filesystem>
#include <functional>
#include <iostream>
#include <set>
#include <sstream>
#include <string>
#include <vector>

namespace {

int g_Failures = 0;
// Raw Jolt/float state is not bit-identical across compilers/libm/CPUs, so the
// recorded metadata hash is owner-host evidence by default; CI checks exact
// replay self-consistency instead. Pass --exact-hash to require metadata too.
bool g_ExactHash = false;

#define EXPECT(condition)                                                                          \
    do {                                                                                           \
        if (!(condition)) {                                                                        \
            ++g_Failures;                                                                          \
            std::cerr << "  FAIL " << __FILE__ << ':' << __LINE__ << ": " #condition "\n";         \
        }                                                                                          \
    } while (false)

const std::filesystem::path kAssetRoot = SCENE3D_ASSET_ROOT;
const std::filesystem::path kRecordingPath = kAssetRoot / "scene3d" / "demo.rec";
const std::filesystem::path kKeyScriptPath =
    std::filesystem::path(SCENE3D_TEST_DATA) / "playthrough.keys";

std::filesystem::path FreshDirectory(const std::string &name) {
    const auto stamp = std::chrono::steady_clock::now().time_since_epoch().count();
    const auto path =
        std::filesystem::temp_directory_path() /
        ("lantern-yard-" + name + "-" + std::to_string(static_cast<long long>(stamp)));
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
    while (std::getline(in, line)) {
        if (line == "end") {
            return true;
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
    error = "key script truncated";
    return false;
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
    explicit Harness(Lantern::GameOptions options)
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

    Lantern::Game game;
    Lantern::ResourceReport final;
    std::function<void(Harness &)> onTick;
    std::uint64_t frames = 0;
    std::uint64_t frameLimit = 0;
    int ticksThisFrame = 0;
    std::uint64_t multiTickFrames = 0;
};

Lantern::GameOptions BaseOptions(const std::filesystem::path &saves) {
    Lantern::GameOptions options;
    options.assetRoot = kAssetRoot;
    options.saveDirectory = saves;
    options.render = false;
    options.nullAudio = true;
    options.pauseOnFocusLoss = false;
    return options;
}

void UseLockstepClock() {
    Fake::Reset();
    Fake::step = 1.0 / 60.0; // exactly one fixed tick per frame (checked below)
}

// ---------------------------------------------------------------------------
// Autopilot (used only to generate the recording)
// ---------------------------------------------------------------------------

class Autopilot {
  public:
    explicit Autopilot(Harness &app) : m_App(app) {}

    const std::vector<KeyEvent> &Events() const { return m_Events; }
    const std::string &Failure() const { return m_Failure; }

    void Frame(std::uint64_t frame) {
        m_Frame = frame;
        const Lantern::Game &game = m_App.game;
        const std::string state = game.GetStateName();
        if (state != m_State) {
            m_State = state;
            m_StateFrames = 0;
        }
        ++m_StateFrames;
        if (state == "title") {
            ReleaseMovement();
            if (m_StateFrames == 20) {
                Tap(GLFW_KEY_ENTER); // NEW GAME (no save yet)
            }
            return;
        }
        if (state == "pause") {
            ReleaseMovement();
            if (m_StateFrames == 45) {
                Tap(GLFW_KEY_ESCAPE); // resume through the pause action
            }
            return;
        }
        if (state != "play") {
            ReleaseMovement();
            return;
        }
        if (++m_PhaseFrames > 60 * 60) {
            m_Failure = "phase " + std::to_string(m_Phase) + " timed out";
            m_App.game.RequestQuit();
            return;
        }
        const Lantern::PlayerView player = game.GetPlayer();
        const auto lit = game.GetLanterns();
        switch (m_Phase) {
        case 0: // lantern A, in the open, running
            if (lit[0]) {
                Next();
                return;
            }
            Steer(player, game.GetLanternPosition(0), true);
            return;
        case 1: // exercise pause/resume, a jump and a camera turn
            ReleaseMovement();
            if (m_PhaseFrames == 5) {
                Tap(GLFW_KEY_ESCAPE);
            } else if (m_PhaseFrames == 20) {
                Tap(GLFW_KEY_SPACE);
            } else if (m_PhaseFrames >= 70 && m_PhaseFrames < 100) {
                Set(GLFW_KEY_E, true);
            } else if (m_PhaseFrames >= 100 && m_PhaseFrames < 130) {
                Set(GLFW_KEY_E, false);
                Set(GLFW_KEY_Q, true);
            } else if (m_PhaseFrames >= 130) {
                Set(GLFW_KEY_Q, false);
                Next();
            }
            return;
        case 2: { // stand behind the puzzle crate, on the far side from the plate
            const Engine::Vec3 crate = game.GetPuzzleCratePosition();
            const Engine::Vec3 plate = game.GetPlatePosition();
            const Engine::Vec3 push = Direction(crate, plate);
            if (Steer(player, crate - push * 1.25f, false, 0.12f)) {
                Next();
            }
            return;
        }
        case 3: { // push it onto the plate
            if (game.IsGateOpen()) {
                Next();
                return;
            }
            const Engine::Vec3 crate = game.GetPuzzleCratePosition();
            const Engine::Vec3 plate = game.GetPlatePosition();
            const Engine::Vec3 push = Direction(crate, plate);
            // Aim through the crate centre toward the plate; the steering keeps
            // the character lined up so the crate does not slide sideways.
            Steer(player, crate + push * 2.0f, false, 0.0f);
            return;
        }
        case 4: // back off, then over to the steps
            if (Steer(player, {2.0f, 0.0f, 4.0f}, true, 0.4f)) {
                Next();
            }
            return;
        case 5: // up the steps to lantern B
            if (lit[1]) {
                Next();
                return;
            }
            Steer(player, game.GetLanternPosition(1), false);
            return;
        case 6: // down again
            if (Steer(player, {2.0f, 0.0f, 4.0f}, false, 0.4f)) {
                Next();
            }
            return;
        case 7: // line up with the gate opening
            if (Steer(player, {0.0f, 0.0f, -3.0f}, true, 0.3f)) {
                Next();
            }
            return;
        case 8: // through the gate to lantern C
            if (lit[2]) {
                Next();
                return;
            }
            Steer(player, game.GetLanternPosition(2), false);
            return;
        case 9: // to the exit
            Steer(player, game.GetExitPosition(), true);
            return;
        default:
            ReleaseMovement();
            return;
        }
    }

  private:
    static Engine::Vec3 Direction(Engine::Vec3 from, Engine::Vec3 to) {
        Engine::Vec3 d{to.x - from.x, 0.0f, to.z - from.z};
        const float length = std::sqrt(d.x * d.x + d.z * d.z);
        return length > 1e-4f ? d / length : Engine::Vec3{0, 0, -1};
    }

    void Next() {
        ++m_Phase;
        m_PhaseFrames = 0;
        ReleaseMovement();
    }

    // Presses camera-relative movement keys toward `target`; true on arrival.
    bool Steer(const Lantern::PlayerView &player, Engine::Vec3 target, bool run,
               float arrive = 0.25f) {
        const float yaw = m_App.game.GetCameraYaw();
        const float dx = target.x - player.position.x;
        const float dz = target.z - player.position.z;
        const float distance = std::sqrt(dx * dx + dz * dz);
        if (arrive > 0.0f && distance < arrive) {
            ReleaseMovement();
            return true;
        }
        const float forward = dx * -std::sin(yaw) + dz * -std::cos(yaw);
        const float right = dx * std::cos(yaw) + dz * -std::sin(yaw);
        const float dead = std::max(0.08f, std::min(0.35f, distance * 0.25f));
        Set(GLFW_KEY_W, forward > dead);
        Set(GLFW_KEY_S, forward < -dead);
        Set(GLFW_KEY_D, right > dead);
        Set(GLFW_KEY_A, right < -dead);
        Set(GLFW_KEY_LEFT_SHIFT, run && distance > 3.0f);
        return false;
    }

    void ReleaseMovement() {
        for (const int key :
             {GLFW_KEY_W, GLFW_KEY_A, GLFW_KEY_S, GLFW_KEY_D, GLFW_KEY_LEFT_SHIFT}) {
            Set(key, false);
        }
    }

    void Set(int key, bool down) {
        const bool held = m_Held.count(key) != 0;
        if (down == held) {
            return;
        }
        const int action = down ? GLFW_PRESS : GLFW_RELEASE;
        Fake::Key(m_App.GetWindow(), key, action);
        m_Events.push_back({m_Frame, key, action});
        if (down) {
            m_Held.insert(key);
        } else {
            m_Held.erase(key);
        }
    }

    void Tap(int key) {
        Set(key, false);
        Set(key, true);
        Set(key, false);
    }

    Harness &m_App;
    std::uint64_t m_Frame = 0;
    std::set<int> m_Held;
    std::vector<KeyEvent> m_Events;
    std::string m_State;
    int m_StateFrames = 0;
    int m_Phase = 0;
    int m_PhaseFrames = 0;
    std::string m_Failure;
};

int Record(const std::filesystem::path &recordingPath, const std::filesystem::path &keysPath) {
    UseLockstepClock();
    const auto saves = FreshDirectory("record");
    Lantern::GameOptions options = BaseOptions(saves);
    options.record = true;
    options.exitAfterVictoryTicks = 60;
    std::uint64_t frame = 0;
    std::string transcript;
    const bool trace = std::getenv("PLAYTHROUGH_TRACE") != nullptr;
    {
        Harness app(options);
        app.frameLimit = 60u * 60u * 8u;
        Autopilot pilot(app);
        Fake::poll = [&] { pilot.Frame(frame++); };
        std::string lastState;
        app.onTick = [&](Harness &harness) {
            const std::string state = harness.game.GetStateName();
            if (state != lastState) {
                transcript +=
                    "tick " + std::to_string(harness.game.GetTick()) + " -> " + state + "\n";
                lastState = state;
            }
            if (trace && harness.game.GetTick() % 60 == 0 && state == "play") {
                const auto player = harness.game.GetPlayer();
                const auto crate = harness.game.GetPuzzleCratePosition();
                std::cout << "t=" << harness.game.GetTick() << " player=" << player.position.x
                          << ',' << player.position.y << ',' << player.position.z
                          << " anim=" << player.animation << " crate=" << crate.x << ',' << crate.z
                          << " gate=" << harness.game.IsGateOpen() << '\n';
            }
        };
        app.Run();
        Fake::Reset();
        const Lantern::GameStats &stats = app.game.GetStats();
        std::cout << transcript;
        std::cout << "autopilot: ticks=" << app.game.GetTick() << " victory=" << stats.victory
                  << " lanterns=" << stats.lanternsLit << " gate=" << stats.gateOpened
                  << " jumps=" << stats.jumps << " saves=" << stats.saves << '\n';
        if (!pilot.Failure().empty() || !stats.victory || app.multiTickFrames != 0) {
            std::cerr << "autopilot did not finish in lockstep: " << pilot.Failure() << '\n';
            return 1;
        }
        Engine::ActionRecording recording = app.game.GetRecording();
        recording.SetMetadata("source", "Scene3DPlaythrough --record (scripted autopilot)");
        recording.SetMetadata("hash", Lantern::HashToHex(app.game.GetHash()));
        recording.SetMetadata("ticks", std::to_string(app.game.GetTick()));
        recording.SetMetadata("lanterns", std::to_string(stats.lanternsLit));
        recording.SetMetadata("jumps", std::to_string(stats.jumps));
        recording.SetMetadata("saves", std::to_string(stats.saves));
        recording.SetMetadata("victory_tick", std::to_string(stats.victoryTick));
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

void ExpectRunMatches(const Lantern::Game &game, const Engine::ActionRecording &recording) {
    const Lantern::GameStats &stats = game.GetStats();
    EXPECT(stats.victory);
    EXPECT(stats.gateOpened);
    EXPECT(stats.lanternsLit == 3);
    EXPECT(std::to_string(stats.jumps) == recording.GetMetadata("jumps"));
    EXPECT(std::to_string(stats.victoryTick) == recording.GetMetadata("victory_tick"));
    EXPECT(std::to_string(game.GetTick()) == recording.GetMetadata("ticks"));
    if (g_ExactHash) {
        EXPECT(Lantern::HashToHex(game.GetHash()) == recording.GetMetadata("hash"));
    }
}

void ExpectNoResources(const Harness &app) {
    EXPECT(app.final.liveAssets == 0);
    EXPECT(app.final.liveVoices == 0);
    EXPECT(app.final.liveRenderResources == 0);
}

// Gate B: the raw key script drives keyboard events through the fake platform;
// the game must consume exactly the recorded ActionFrame on every tick and end
// in the recorded logical state. The returned hash is the reference for
// replay self-consistency within this process/host.
std::uint64_t CheckKeyScriptPlaythrough(const Fixture &fixture) {
    std::cout << "[ RUN  ] key-script playthrough through the fake platform\n";
    UseLockstepClock();
    const auto saves = FreshDirectory("keys");
    Lantern::GameOptions options = BaseOptions(saves);
    options.exitAfterVictoryTicks = 60;
    std::uint64_t mismatches = 0;
    std::uint64_t firstMismatch = 0;
    std::uint64_t resultHash = 0;
    std::set<std::string> states;
    std::set<std::string> animations;
    bool sawSave = false;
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
            if (harness.game.GetLastTickInput() != expected && mismatches++ == 0) {
                firstMismatch = tick;
            }
            states.insert(harness.game.GetStateName());
            animations.insert(harness.game.GetPlayer().animation);
            sawSave = sawSave || std::filesystem::exists(harness.game.GetSavePath());
        };
        app.Run();
        Fake::Reset();
        if (mismatches != 0) {
            std::cerr << "  first input mismatch at tick " << firstMismatch << '\n';
        }
        EXPECT(mismatches == 0);
        EXPECT(app.multiTickFrames == 0);
        EXPECT(next == fixture.keys.size());
        ExpectRunMatches(app.game, fixture.recording);
        for (const char *state : {"title", "play", "pause", "victory"}) {
            EXPECT(states.count(state) == 1);
        }
        for (const char *animation : {"idle", "walk", "run"}) {
            EXPECT(animations.count(animation) == 1);
        }
        EXPECT(sawSave);                                          // checkpoints were written
        EXPECT(!std::filesystem::exists(app.game.GetSavePath())); // victory deletes the save
        EXPECT(app.game.GetStats().jumps >= 1);
        ExpectNoResources(app);
        resultHash = app.game.GetHash();
        std::cout << "  ticks=" << app.game.GetTick() << " frames=" << app.frames
                  << " saves=" << app.game.GetStats().saves
                  << " hash=" << Lantern::HashToHex(resultHash) << '\n';
    }
    EXPECT(Engine::Memory::GetLiveBackingCount() == 0);
    std::filesystem::remove_all(saves);
    return resultHash;
}

// The recording replayed per tick produces the identical simulation at 30, 60,
// 144 and 1000 rendered frames per second, and matches the key-script run.
void CheckRenderRateIndependence(const Fixture &fixture, std::uint64_t expectedHash) {
    for (const double fps : {30.0, 60.0, 144.0, 1000.0}) {
        std::cout << "[ RUN  ] direct replay at " << fps << " frames/s\n";
        Fake::Reset();
        Fake::step = 1.0 / fps;
        const auto saves = FreshDirectory("rate");
        Lantern::GameOptions options = BaseOptions(saves);
        options.replay = &fixture.recording;
        options.exitAfterVictoryTicks = 60;
        {
            Harness app(options);
            app.frameLimit = static_cast<std::uint64_t>(
                static_cast<double>(fixture.recording.GetFrameCount() + 600) * fps / 60.0 + 600.0);
            app.Run();
            Fake::Reset();
            ExpectRunMatches(app.game, fixture.recording);
            EXPECT(app.game.GetHash() == expectedHash);
            ExpectNoResources(app);
            std::cout << "  frames=" << app.frames << " ticks=" << app.game.GetTick()
                      << " hash=" << Lantern::HashToHex(app.game.GetHash()) << '\n';
        }
        std::filesystem::remove_all(saves);
    }
}

// Saves: replay until lantern B is lit (two lanterns + gate saved), quit, then
// CONTINUE from the title restores lanterns, gate and checkpoint position.
void CheckContinueFromSave(const Fixture &fixture) {
    std::cout << "[ RUN  ] continue from a checkpoint save\n";
    UseLockstepClock();
    const auto saves = FreshDirectory("continue");
    Lantern::GameOptions options = BaseOptions(saves);
    options.replay = &fixture.recording;
    Engine::Vec3 checkpoint;
    {
        Harness app(options);
        app.frameLimit = fixture.recording.GetFrameCount();
        app.onTick = [&](Harness &harness) {
            if (harness.game.GetLanterns()[1] && !harness.game.WantsQuit()) {
                checkpoint = harness.game.GetPlayer().position;
                harness.game.RequestQuit();
            }
        };
        app.Run();
        Fake::Reset();
    }
    Engine::Gameplay::SaveData data;
    const auto read = Engine::Gameplay::SaveFile::Read(saves / "yard.save", data);
    EXPECT(read.Ok() && !read.fromBackup);
    EXPECT(data.GetInt("lanterns") == 3); // A and B
    EXPECT(data.GetBool("gate"));
    EXPECT(std::fabs(static_cast<float>(data.GetNumber("checkpoint.x")) - checkpoint.x) < 0.01f);

    UseLockstepClock();
    {
        Harness app(BaseOptions(saves));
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
                const auto lit = harness.game.GetLanterns();
                const auto player = harness.game.GetPlayer();
                EXPECT(lit[0] && lit[1] && !lit[2]);
                EXPECT(harness.game.IsGateOpen());
                EXPECT(!harness.game.IsExitOpen());
                EXPECT(std::fabs(player.position.x - checkpoint.x) < 0.25f);
                EXPECT(std::fabs(player.position.z - checkpoint.z) < 0.25f);
                EXPECT(player.position.y > 1.0f); // on the platform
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

// The pause menu's SAVE AND QUIT writes a save at the current position and
// returns to the title with CONTINUE enabled; the save is checksummed.
void CheckSaveAndQuitMenu() {
    std::cout << "[ RUN  ] pause menu save and quit\n";
    UseLockstepClock();
    const auto saves = FreshDirectory("menu");
    {
        Harness app(BaseOptions(saves));
        app.frameLimit = 400;
        std::uint64_t frame = 0;
        const auto tap = [&](int key) {
            Fake::Key(app.GetWindow(), key, GLFW_PRESS);
            Fake::Key(app.GetWindow(), key, GLFW_RELEASE);
        };
        Fake::poll = [&] {
            if (frame == 10) {
                tap(GLFW_KEY_ENTER); // NEW GAME
            } else if (frame == 20) {
                Fake::Key(app.GetWindow(), GLFW_KEY_A, GLFW_PRESS); // walk west a little
            } else if (frame == 80) {
                Fake::Key(app.GetWindow(), GLFW_KEY_A, GLFW_RELEASE);
            } else if (frame == 100) {
                tap(GLFW_KEY_ESCAPE); // pause
            } else if (frame == 110) {
                tap(GLFW_KEY_DOWN); // SAVE AND QUIT
            } else if (frame == 120) {
                tap(GLFW_KEY_ENTER);
            }
            ++frame;
        };
        std::set<std::string> states;
        std::string lastState;
        Engine::Vec3 paused;
        app.onTick = [&](Harness &harness) {
            const std::string state = harness.game.GetStateName();
            lastState = state;
            if (state == "pause" && states.count("pause") == 0) {
                paused = harness.game.GetPlayer().position;
            }
            states.insert(state);
            if (frame > 200) {
                harness.game.RequestQuit();
            }
        };
        app.Run();
        Fake::Reset();
        EXPECT(states.count("pause") == 1);
        EXPECT(lastState == "title");
        Engine::Gameplay::SaveData data;
        EXPECT(Engine::Gameplay::SaveFile::Read(saves / "yard.save", data).Ok());
        EXPECT(paused.x < -0.5f); // the walk moved the player west
        EXPECT(std::fabs(static_cast<float>(data.GetNumber("checkpoint.x")) - paused.x) < 0.05f);
        EXPECT(data.GetInt("lanterns", -1) == 0);
        ExpectNoResources(app);
    }
    std::filesystem::remove_all(saves);
}

void CheckSoak(const Fixture &fixture, double minutes) {
    std::cout << "[ RUN  ] soak for " << minutes << " simulated minutes\n";
    UseLockstepClock();
    const auto saves = FreshDirectory("soak");
    Lantern::GameOptions options = BaseOptions(saves);
    options.replay = &fixture.recording;
    options.loopReplay = true;
    options.exitAfterVictoryTicks = 60;
    const auto started = std::chrono::steady_clock::now();
    {
        Harness app(options);
        app.frameLimit = static_cast<std::uint64_t>(minutes * 60.0 * 60.0);
        int seenRestarts = 0;
        std::vector<Lantern::ResourceReport> samples;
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
        for (std::size_t i = 0; i < hashes.size(); ++i) {
            if (i > 0)
                EXPECT(hashes[i] == hashes[0]);
            if (g_ExactHash)
                EXPECT(Lantern::HashToHex(hashes[i]) == fixture.recording.GetMetadata("hash"));
        }
        ExpectNoResources(app);
        const double wall =
            std::chrono::duration<double>(std::chrono::steady_clock::now() - started).count();
        std::cout << "  simulated_minutes=" << minutes << " loops=" << seenRestarts
                  << " frames=" << app.frames << " wall_seconds=" << wall << '\n';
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
        int firstArg = 1;
        if (argc >= 2 && std::string(argv[1]) == "--exact-hash") {
            g_ExactHash = true;
            firstArg = 2;
        }
        const int remaining = argc - firstArg;
        if (remaining == 2 && std::string(argv[firstArg]) == "--soak-minutes") {
            CheckSoak(fixture, std::stod(argv[firstArg + 1]));
        } else if (remaining == 0) {
            const std::uint64_t referenceHash = CheckKeyScriptPlaythrough(fixture);
            CheckRenderRateIndependence(fixture, referenceHash);
            CheckContinueFromSave(fixture);
            CheckSaveAndQuitMenu();
            CheckSoak(fixture, 3.0);
        } else {
            std::cerr << "usage: Scene3DPlaythrough [--exact-hash] [--soak-minutes M | "
                         "--record REC KEYS]\n";
            return 2;
        }
    } catch (const std::exception &exception) {
        std::cerr << "FAIL: unhandled exception: " << exception.what() << '\n';
        return 1;
    }
    if (g_Failures == 0) {
        std::cout << "scene3d_playthrough=pass\n";
    }
    return g_Failures == 0 ? 0 : 1;
}
