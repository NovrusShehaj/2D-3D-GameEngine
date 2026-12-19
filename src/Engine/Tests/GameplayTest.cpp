// GameplayTest.cpp
// P12: input actions, recordings, sprite animation, game-state stack, saves,
// checkpoints, camera follow, retained UI, particles, and the ProcessInput
// hook. UI navigation is also exercised end to end through the fake platform.
#include "Engine/Animation/SpriteAnimation.hpp"
#include "Engine/Core/Application.hpp"
#include "Engine/Gameplay/CameraFollow.hpp"
#include "Engine/Gameplay/GameStateStack.hpp"
#include "Engine/Gameplay/SaveGame.hpp"
#include "Engine/Input/ActionMap.hpp"
#include "Engine/Input/ActionRecording.hpp"
#include "Engine/Input/Gamepad.hpp"
#include "Engine/Input/InputNames.hpp"
#include "Engine/Input/Keyboard.hpp"
#include "Engine/Input/Mouse.hpp"
#include "Engine/Render2D/ParticleEmitter.hpp"
#include "Engine/Testing/TestSeams.hpp"
#include "Engine/UI/Canvas.hpp"

#include "AllocationProbe.hpp"
#include "FakePlatform.hpp"
#include "TestFramework.hpp"

#include <GLFW/glfw3.h>

#include <chrono>
#include <cmath>
#include <cstdlib>
#include <filesystem>
#include <fstream>
#include <iostream>
#include <limits>
#include <memory>
#include <string>
#include <vector>

namespace {
using namespace Engine;

void Frame(Keyboard &keyboard) { keyboard.BeginFrame(); }

bool Near(float a, float b, float tolerance = 0.001f) { return std::fabs(a - b) <= tolerance; }

std::filesystem::path TempDirectory(const char *name) {
    const auto stamp = std::chrono::steady_clock::now().time_since_epoch().count();
    const std::filesystem::path path =
        std::filesystem::temp_directory_path() /
        ("engine-p12-" + std::string(name) + "-" + std::to_string(static_cast<long long>(stamp)));
    std::filesystem::remove_all(path);
    std::filesystem::create_directories(path);
    return path;
}

std::string Slurp(const std::filesystem::path &path) {
    std::string text;
    std::string error;
    Gameplay::ReadFile(path, text, error);
    return text;
}

void Spit(const std::filesystem::path &path, const std::string &text) {
    std::ofstream output(path, std::ios::binary | std::ios::trunc);
    output << text;
}

} // namespace

// ---------------------------------------------------------------------------
// Input names and actions
// ---------------------------------------------------------------------------

ENGINE_TEST(gameplay, input_names_round_trip) {
    std::size_t count = 0;
    const Key *keys = GetAllKeys(count);
    CHECK(count == 118);
    for (std::size_t i = 0; i < count; ++i) {
        Key parsed = Key::Unknown;
        CHECK(ParseKey(ToString(keys[i]), parsed));
        CHECK(parsed == keys[i]);
    }
    GamepadAxis axis = GamepadAxis::LeftX;
    CHECK(ParseGamepadAxis("RightTrigger", axis) && axis == GamepadAxis::RightTrigger);
    GamepadButton button = GamepadButton::A;
    CHECK(!ParseGamepadButton("NotAButton", button) && button == GamepadButton::A);
    CHECK(std::string(ToString(static_cast<Key>(9999))) == "?");
}

ENGINE_TEST(gameplay, action_button_edges_and_taps) {
    Keyboard keyboard;
    ActionMap map;
    const ActionId jump = map.AddAction("jump", ActionType::Button);
    CHECK(map.AddBinding(jump, InputBinding::FromKey(Key::Space)));
    CHECK(map.AddBinding(jump, InputBinding::FromKey(Key::Z)));
    CHECK(!map.AddBinding(jump, InputBinding::FromKey(Key::Space))); // duplicate
    CHECK(!map.AddBinding(jump, InputBinding::FromKey(Key::Unknown)));

    Frame(keyboard);
    keyboard.SetKeyState(Key::Space, KeyAction::Press);
    ActionFrame frame = map.Update(&keyboard, nullptr, nullptr);
    CHECK(frame.IsDown(jump) && frame.WasPressed(jump) && !frame.WasReleased(jump));

    Frame(keyboard);
    keyboard.SetKeyState(Key::Z, KeyAction::Press); // second binding while held: no new edge
    frame = map.Update(&keyboard, nullptr, nullptr);
    CHECK(frame.IsDown(jump) && !frame.WasPressed(jump));

    Frame(keyboard);
    keyboard.SetKeyState(Key::Space, KeyAction::Release);
    keyboard.SetKeyState(Key::Z, KeyAction::Release);
    frame = map.Update(&keyboard, nullptr, nullptr);
    CHECK(!frame.IsDown(jump) && frame.WasReleased(jump) && !frame.WasPressed(jump));

    Frame(keyboard);
    keyboard.SetKeyState(Key::Space, KeyAction::Press);
    keyboard.SetKeyState(Key::Space, KeyAction::Release); // tap inside one frame
    frame = map.Update(&keyboard, nullptr, nullptr);
    CHECK(!frame.IsDown(jump) && frame.WasPressed(jump) && frame.WasReleased(jump));

    Frame(keyboard);
    frame = map.Update(&keyboard, nullptr, nullptr);
    CHECK(!frame.IsDown(jump) && !frame.WasPressed(jump) && !frame.WasReleased(jump));

    // Re-press: held, then released and pressed again inside one frame.
    Frame(keyboard);
    keyboard.SetKeyState(Key::Space, KeyAction::Press);
    map.Update(&keyboard, nullptr, nullptr);
    Frame(keyboard);
    keyboard.SetKeyState(Key::Space, KeyAction::Release);
    keyboard.SetKeyState(Key::Space, KeyAction::Press);
    frame = map.Update(&keyboard, nullptr, nullptr);
    CHECK(frame.IsDown(jump) && frame.WasPressed(jump) && frame.WasReleased(jump));
    Frame(keyboard);
    keyboard.SetKeyState(Key::Space, KeyAction::Release);
    map.Update(&keyboard, nullptr, nullptr);

    bool threw = false;
    try {
        map.AddAction("jump", ActionType::Button);
    } catch (const std::invalid_argument &) {
        threw = true;
    }
    CHECK(threw);
    threw = false;
    try {
        map.AddAction("bad name", ActionType::Button);
    } catch (const std::invalid_argument &) {
        threw = true;
    }
    CHECK(threw);
}

ENGINE_TEST(gameplay, action_axis_dead_zone_and_quantization) {
    Fake::Reset();
    Fake::pads[0].present = true;
    Gamepad pad(0);
    Keyboard keyboard;
    ActionMap map;
    const ActionId move = map.AddAction("move", ActionType::Axis, 0.2f);
    const ActionId crouch = map.AddAction("crouch", ActionType::Button, 0.2f);
    CHECK(map.AddBinding(move, InputBinding::FromKey(Key::Left, -1.0f)));
    CHECK(map.AddBinding(move, InputBinding::FromKey(Key::Right, 1.0f)));
    CHECK(map.AddBinding(move, InputBinding::FromGamepadAxis(GamepadAxis::LeftX, 1.0f)));
    CHECK(map.AddBinding(crouch, InputBinding::FromGamepadAxis(GamepadAxis::LeftY, 1.0f)));
    CHECK(!map.AddBinding(move, InputBinding::FromGamepadAxis(GamepadAxis::LeftX, 0.5f)));
    CHECK(map.AddBinding(move, InputBinding::FromGamepadAxis(GamepadAxis::RightX, -0.5f)));

    Fake::pads[0].state.axes[GLFW_GAMEPAD_AXIS_LEFT_X] = 0.15f; // inside the dead zone
    pad.Update();
    ActionFrame frame = map.Update(&keyboard, nullptr, &pad);
    CHECK(frame.GetRawValue(move) == 0 && !frame.IsDown(move));

    Fake::pads[0].state.axes[GLFW_GAMEPAD_AXIS_LEFT_X] = 0.6f; // (0.6-0.2)/0.8 = 0.5
    pad.Update();
    frame = map.Update(&keyboard, nullptr, &pad);
    CHECK(frame.GetRawValue(move) == 64);
    CHECK(Near(frame.GetValue(move), 64.0f / 127.0f));
    CHECK(frame.IsDown(move) && frame.WasPressed(move));

    Fake::pads[0].state.axes[GLFW_GAMEPAD_AXIS_LEFT_X] = 0.0f;
    pad.Update();
    keyboard.SetKeyState(Key::Left, KeyAction::Press);
    frame = map.Update(&keyboard, nullptr, &pad);
    CHECK(frame.GetRawValue(move) == -127);
    keyboard.SetKeyState(Key::Right, KeyAction::Press); // opposing keys cancel
    frame = map.Update(&keyboard, nullptr, &pad);
    CHECK(frame.GetRawValue(move) == 0 && frame.WasReleased(move));

    // Button bound to the positive half of an axis.
    Fake::pads[0].state.axes[GLFW_GAMEPAD_AXIS_LEFT_Y] = -0.9f;
    pad.Update();
    frame = map.Update(&keyboard, nullptr, &pad);
    CHECK(!frame.IsDown(crouch));
    Fake::pads[0].state.axes[GLFW_GAMEPAD_AXIS_LEFT_Y] = 0.9f;
    pad.Update();
    frame = map.Update(&keyboard, nullptr, &pad);
    CHECK(frame.IsDown(crouch) && frame.WasPressed(crouch));

    // Disconnect resets the gamepad contribution.
    Fake::pads[0].present = false;
    pad.Update();
    frame = map.Update(&keyboard, nullptr, &pad);
    CHECK(!frame.IsDown(crouch) && frame.WasReleased(crouch));
    CHECK(ActionFrame::Quantize(2.0f) == 127 && ActionFrame::Quantize(-5.0f) == -127);
    CHECK(ActionFrame::Quantize(std::nanf("")) == 0);
    Fake::Reset();
}

ENGINE_TEST(gameplay, action_latch_hands_edges_to_one_tick) {
    ActionFrame pressed;
    pressed.Set(0, true, true, false, 0);
    ActionFrame held;
    held.Set(0, true, false, false, 0);

    ActionLatch latch;
    latch.Push(pressed);
    ActionFrame tick = latch.Consume();
    CHECK(tick.IsDown(0) && tick.WasPressed(0));
    tick = latch.Consume(); // second tick in the same frame: held only
    CHECK(tick.IsDown(0) && !tick.WasPressed(0));

    // Two frames without a tick: edges accumulate, held follows the latest.
    ActionFrame released;
    released.Set(0, false, false, true, 0);
    latch.Push(pressed);
    latch.Push(released);
    tick = latch.Consume();
    CHECK(!tick.IsDown(0) && tick.WasPressed(0) && tick.WasReleased(0));
    latch.Reset();
    tick = latch.Consume();
    CHECK(tick == ActionFrame());
}

ENGINE_TEST(gameplay, action_rebind_capture_suppression_and_cancel) {
    Fake::Reset();
    Fake::pads[0].present = true;
    Gamepad pad(0);
    Keyboard keyboard;
    ActionMap map;
    const ActionId jump = map.AddAction("jump", ActionType::Button);
    const ActionId move = map.AddAction("move", ActionType::Axis);
    map.AddBinding(jump, InputBinding::FromKey(Key::Space));
    map.AddBinding(move, InputBinding::FromKey(Key::Left, -1.0f));

    CHECK(!map.BeginRebind(jump, 5));
    CHECK(map.BeginRebind(jump, 0));
    CHECK(map.GetRebindStatus() == ActionMap::RebindStatus::Listening);
    Frame(keyboard);
    keyboard.SetKeyState(Key::Space, KeyAction::Press); // old key is not special
    keyboard.SetKeyState(Key::K, KeyAction::Press);
    ActionFrame frame = map.Update(&keyboard, nullptr, &pad);
    CHECK(map.GetRebindStatus() == ActionMap::RebindStatus::Captured);
    CHECK(!frame.IsDown(jump)); // nothing fires while listening
    REQUIRE(map.GetBindings(jump).size() == 1);
    // Key enumeration is in enum order, so Space (32) is captured before K.
    CHECK(map.GetBindings(jump)[0] == InputBinding::FromKey(Key::Space));
    map.AcknowledgeRebind();

    // Rebind again with a single fresh key.
    keyboard.SetKeyState(Key::Space, KeyAction::Release);
    keyboard.SetKeyState(Key::K, KeyAction::Release);
    Frame(keyboard);
    map.Update(&keyboard, nullptr, &pad);
    CHECK(map.BeginRebind(jump, 0));
    Frame(keyboard);
    keyboard.SetKeyState(Key::K, KeyAction::Press);
    map.Update(&keyboard, nullptr, &pad);
    CHECK(map.GetLastCapturedBinding() == InputBinding::FromKey(Key::K));
    map.AcknowledgeRebind();
    CHECK(map.GetRebindStatus() == ActionMap::RebindStatus::Idle);
    Frame(keyboard);
    frame = map.Update(&keyboard, nullptr, &pad);
    CHECK(!frame.IsDown(jump) && !frame.WasPressed(jump)); // suppressed while still held
    Frame(keyboard);
    keyboard.SetKeyState(Key::K, KeyAction::Release);
    map.Update(&keyboard, nullptr, &pad);
    Frame(keyboard);
    keyboard.SetKeyState(Key::K, KeyAction::Press);
    frame = map.Update(&keyboard, nullptr, &pad);
    CHECK(frame.IsDown(jump) && frame.WasPressed(jump));
    keyboard.SetKeyState(Key::K, KeyAction::Release);

    // Cancel leaves bindings unchanged.
    const auto before = map.GetBindings(jump);
    CHECK(map.BeginRebind(jump, 0));
    Frame(keyboard);
    keyboard.SetKeyState(Key::Escape, KeyAction::Press);
    map.Update(&keyboard, nullptr, &pad);
    CHECK(map.GetRebindStatus() == ActionMap::RebindStatus::Cancelled);
    CHECK(map.GetBindings(jump) == before);
    map.AcknowledgeRebind();
    keyboard.SetKeyState(Key::Escape, KeyAction::Release);

    // Gamepad axis capture keeps the requested direction for an axis slot.
    CHECK(map.BeginRebind(move, 1, 1.0f));
    Frame(keyboard);
    Fake::pads[0].state.axes[GLFW_GAMEPAD_AXIS_LEFT_X] = -0.8f;
    pad.Update();
    map.Update(&keyboard, nullptr, &pad);
    CHECK(map.GetRebindStatus() == ActionMap::RebindStatus::Captured);
    REQUIRE(map.GetBindings(move).size() == 2);
    CHECK(map.GetBindings(move)[1] == InputBinding::FromGamepadAxis(GamepadAxis::LeftX, -1.0f));
    Fake::Reset();
}

ENGINE_TEST(gameplay, action_bindings_round_trip_and_reject_invalid) {
    ActionMap original;
    const ActionId jump = original.AddAction("jump", ActionType::Button);
    const ActionId move = original.AddAction("move", ActionType::Axis, 0.3f);
    original.SetBindings(
        jump, {InputBinding::FromKey(Key::K), InputBinding::FromGamepadButton(GamepadButton::A)});
    original.SetBindings(move,
                         {InputBinding::FromKey(Key::A, -1.0f), InputBinding::FromKey(Key::D, 1.0f),
                          InputBinding::FromGamepadAxis(GamepadAxis::LeftX, 1.0f)});
    original.SetDeadZone(move, 0.25f);
    const std::string saved = original.SaveBindings();

    ActionMap loaded;
    const ActionId loadedMove = loaded.AddAction("move", ActionType::Axis);
    const ActionId loadedJump = loaded.AddAction("jump", ActionType::Button);
    std::string error;
    CHECK(loaded.LoadBindings(saved, error));
    CHECK(error.empty());
    CHECK(loaded.GetBindings(loadedJump) == original.GetBindings(jump));
    CHECK(loaded.GetBindings(loadedMove) == original.GetBindings(move));
    CHECK(Near(loaded.GetDeadZone(loadedMove), 0.25f));
    CHECK(loaded.SaveBindings().find("\"code\": \"K\"") != std::string::npos);

    const auto unchanged = loaded.GetBindings(loadedJump);
    const auto rejects = [&](const std::string &json, const char *expected) {
        std::string message;
        const bool ok = loaded.LoadBindings(json, message);
        CHECK(!ok);
        CHECK(message.find(expected) != std::string::npos);
        CHECK(loaded.GetBindings(loadedJump) == unchanged);
    };
    rejects("{ not json", "not valid JSON");
    rejects(R"({"format":"Other","version":1,"actions":[]})", "unknown format");
    rejects(R"({"format":"GameEngine.InputBindings","version":2,"actions":[]})", "newer");
    rejects(R"({"format":"GameEngine.InputBindings","actions":[]})", "no version");
    rejects(R"({"format":"GameEngine.InputBindings","version":1,"actions":[
        {"name":"jump","bindings":[{"device":"Key","code":"Space","scale":1}]},
        {"name":"move","bindings":[{"device":"Joystick","code":"A","scale":1}]}]})",
            "unknown device");
    rejects(R"({"format":"GameEngine.InputBindings","version":1,"actions":[
        {"name":"jump","bindings":[{"device":"Key","code":"NoSuchKey","scale":1}]}]})",
            "unknown code");
    rejects(R"({"format":"GameEngine.InputBindings","version":1,"actions":[
        {"name":"jump","bindings":[{"device":"Key","code":"Space","scale":0}]}]})",
            "invalid");
    rejects(R"({"format":"GameEngine.InputBindings","version":1,"actions":[
        {"name":"jump","deadZone":2,"bindings":[]}]})",
            "dead zone");

    // Unknown actions are skipped so older/newer action sets still load.
    CHECK(loaded.LoadBindings(R"({"format":"GameEngine.InputBindings","version":1,"actions":[
        {"name":"retired","bindings":[]},
        {"name":"jump","bindings":[{"device":"MouseButton","code":"Left","scale":1}]}]})",
                              error));
    CHECK(loaded.GetBindings(loadedJump).size() == 1);
    CHECK(loaded.GetBindings(loadedJump)[0].device == BindingDevice::MouseButton);
}

// ENG-P0-005 (F08): a malformed shape is an error, never "no bindings", and a
// rejected file changes nothing (bindings, dead zones, or suppressions).
ENGINE_TEST(gameplay, malformed_binding_shapes_never_clear_bindings) {
    ActionMap map;
    const ActionId jump = map.AddAction("jump", ActionType::Button);
    const ActionId move = map.AddAction("move", ActionType::Axis, 0.3f);
    map.SetBindings(jump, {InputBinding::FromKey(Key::Space)});
    map.SetBindings(move, {InputBinding::FromKey(Key::A, -1.0f)});
    const std::string before = map.SaveBindings();
    const std::string head = R"({"format":"GameEngine.InputBindings","version":1,"actions":)";
    const struct {
        std::string json;
        const char *expect;
    } cases[] = {
        {head + R"([{"name":"jump","bindings":false}]})", "bindings"},
        {head + R"([{"name":"jump","bindings":{}}]})", "bindings"},
        {head + R"([{"name":"jump"}]})", "bindings"},
        {head + R"([{"name":"jump","bindings":[7]}]})", "bindings.0"},
        {head + R"([{"name":"jump","bindings":[{"device":"Key","code":"K","scale":"1"}]}]})",
         "scale"},
        {head + R"([{"name":"jump","bindings":[{"device":"Key","code":"K","sclae":1}]}]})",
         "sclae"},
        {head + R"([{"name":"jump","bindings":[{"device":1,"code":"K"}]}]})", "device"},
        {head + R"([{"name":"jump","deadZone":"0.2","bindings":[]}]})", "dead zone"},
        {head + R"([{"name":7,"bindings":[]}]})", "name"},
        {head + R"([5]})", "actions.0"},
        {head + R"({}})", "actions"},
        {head + R"(false})", "actions"},
        {R"({"format":"GameEngine.InputBindings","version":1})", "actions"},
        {R"({"format":"GameEngine.InputBindings","version":"1","actions":[]})", "version"},
        {head + R"([], "extra":1})", "extra"},
        {head + R"([]} trailing)", "JSON"},
        {head + "[" + std::string(200, '[') + std::string(200, ']') + "]}", "JSON"},
    };
    for (const auto &item : cases) {
        std::string error;
        CHECK(!map.LoadBindings(item.json, error));
        const bool named = error.find(item.expect) != std::string::npos;
        CHECK(named);
        if (!named) {
            std::cerr << "  binding case " << item.json << ": " << error << '\n';
        }
        CHECK(map.SaveBindings() == before);
    }
    // Size limits: file bytes, action count, and bindings per action.
    std::string error;
    CHECK(!map.LoadBindings(std::string(ActionMap::kMaxBindingFileBytes + 1, ' '), error));
    CHECK(error.find("exceeds") != std::string::npos);
    std::string manyActions = head + "[";
    for (std::size_t i = 0; i <= ActionMap::kMaxBindingFileActions; ++i) {
        manyActions += std::string(i == 0 ? "" : ",") + R"({"name":"a)" + std::to_string(i) +
                       R"(","bindings":[]})";
    }
    CHECK(!map.LoadBindings(manyActions + "]}", error));
    std::string manyBindings = head + R"([{"name":"jump","bindings":[)";
    for (std::size_t i = 0; i <= ActionMap::kMaxBindingsPerAction; ++i) {
        manyBindings += std::string(i == 0 ? "" : ",") + R"({"device":"Key","code":"K"})";
    }
    CHECK(!map.LoadBindings(manyBindings + "]}]}", error));
    CHECK(map.SaveBindings() == before);
    // A valid file still loads, and an action with an empty list is cleared on purpose.
    CHECK(map.LoadBindings(head + R"([{"name":"jump","bindings":[]}]})", error));
    CHECK(map.GetBindings(jump).empty() && map.GetBindings(move).size() == 1);
}

// ENG-P0-005 (F08): reads are bounded before buffering.
ENGINE_TEST(gameplay, file_reads_are_capped) {
    const auto directory = TempDirectory("readcap");
    Spit(directory / "exact.bin", std::string(1024, 'x'));
    Spit(directory / "over.bin", std::string(1025, 'x'));
    std::string out = "stale";
    std::string error;
    CHECK(Gameplay::ReadFile(directory / "exact.bin", out, error, 1024) && out.size() == 1024);
    CHECK(!Gameplay::ReadFile(directory / "over.bin", out, error, 1024));
    CHECK(out.empty() && error.find("larger than") != std::string::npos);
    // The write path's read-back is bounded by the payload itself (empty included).
    CHECK(Gameplay::WriteFileAtomic(directory / "empty.bin", "", error));
    CHECK(std::filesystem::exists(directory / "empty.bin") &&
          Slurp(directory / "empty.bin").empty());
    // An oversized primary save is unreadable; Read falls back to the backup.
    const auto path = directory / "slot.save";
    Gameplay::SaveData data;
    data.SetInt("level", 4);
    REQUIRE(Gameplay::SaveFile::Write(path, data, error));
    REQUIRE(Gameplay::SaveFile::Write(path, data, error));
    Spit(path, std::string(static_cast<std::size_t>(Gameplay::SaveFile::kMaxFileBytes) + 1, ' '));
    Gameplay::SaveData loaded;
    const auto result = Gameplay::SaveFile::Read(path, loaded);
    CHECK(result.Ok() && result.fromBackup && loaded == data);
    std::filesystem::remove_all(directory);
}

ENGINE_TEST(gameplay, action_recording_round_trip_and_strict_parse) {
    ActionRecording recording;
    ActionFrame idle;
    ActionFrame moving;
    moving.Set(0, true, true, false, 127);
    moving.Set(3, false, false, true, -42);
    for (int i = 0; i < 100; ++i) {
        recording.Append(idle);
    }
    recording.Append(moving);
    for (int i = 0; i < 20; ++i) {
        recording.Append(idle);
    }
    CHECK(recording.SetMetadata("hash", "0123abcd"));
    CHECK(!recording.SetMetadata("bad key", "x"));
    CHECK(!recording.SetMetadata("key", "multi\nline"));
    CHECK(recording.GetFrameCount() == 121);
    CHECK(recording.GetRunCount() == 3);

    const std::string text = recording.Serialize();
    ActionRecording parsed;
    std::string error;
    REQUIRE(parsed.Deserialize(text, error));
    CHECK(parsed.GetFrameCount() == 121);
    CHECK(parsed.GetMetadata("hash") == "0123abcd");
    for (std::size_t i = 0; i < 121; ++i) {
        ActionFrame a;
        ActionFrame b;
        CHECK(recording.GetFrame(i, a) && parsed.GetFrame(i, b));
        CHECK(a == b);
    }
    ActionFrame out;
    CHECK(!parsed.GetFrame(121, out));
    CHECK(parsed.GetFrame(50, out) && out == idle); // random access after sequential reads
    CHECK(parsed.GetFrame(100, out) && out == moving);

    const auto rejects = [&](const std::string &bad, const char *expected) {
        ActionRecording target = parsed;
        std::string message;
        CHECK(!target.Deserialize(bad, message));
        CHECK(message.find(expected) != std::string::npos);
        CHECK(target.GetFrameCount() == 121); // transactional
    };
    rejects(text.substr(0, text.rfind("end")), "truncated");
    rejects("GameEngine.ActionRecording 9\nframes 0\nend\n", "newer");
    rejects("Bogus 1\nframes 0\nend\n", "header");
    rejects("GameEngine.ActionRecording 1\nframes 2\n1 0 0 0\nend\n", "declared");
    rejects("GameEngine.ActionRecording 1\nframes 1\n1 0 0 0 40:3\nend\n", "invalid action value");
    rejects("GameEngine.ActionRecording 1\nframes 1\n1 zz 0 0\nend\n", "invalid frame run");
    rejects("GameEngine.ActionRecording 1\nframes 1\n1 0 0 0\nend\nextra\n", "after 'end'");
    rejects("", "empty");
}

// ---------------------------------------------------------------------------
// Animation
// ---------------------------------------------------------------------------

namespace {
Animation::AnimationClip MakeClip(const char *name, int frames, bool loop, float duration = 0.1f) {
    Animation::AnimationClip clip;
    clip.name = name;
    clip.loop = loop;
    for (int i = 0; i < frames; ++i) {
        clip.frames.push_back({Rect(static_cast<float>(i) * 16.0f, 0, 16, 16), duration});
    }
    return clip;
}
} // namespace

ENGINE_TEST(gameplay, animator_loops_holds_and_is_rate_independent) {
    const Animation::AnimationClip run = MakeClip("run", 3, true);
    Animation::SpriteAnimator animator;
    animator.Play(&run);
    animator.Update(0.25f);
    CHECK(animator.GetFrameIndex() == 2);
    animator.Update(0.1f);
    CHECK(animator.GetFrameIndex() == 0 && animator.GetLoopCount() == 1);

    // Same total time split differently lands on the same frame (0.45 s is
    // mid-frame, away from float-sensitive 0.1 s boundaries).
    Animation::SpriteAnimator coarse;
    Animation::SpriteAnimator fine;
    coarse.Play(&run);
    fine.Play(&run);
    coarse.Update(0.45f);
    for (int i = 0; i < 45; ++i) {
        fine.Update(0.01f);
    }
    CHECK(coarse.GetFrameIndex() == 1 && fine.GetFrameIndex() == 1);
    CHECK(coarse.GetLoopCount() == 1 && fine.GetLoopCount() == 1);

    const Animation::AnimationClip once = MakeClip("once", 2, false);
    animator.Play(&once);
    animator.Update(1.0f);
    CHECK(animator.IsFinished() && animator.GetFrameIndex() == 1);
    animator.Update(1.0f);
    CHECK(animator.GetFrameIndex() == 1);
    animator.Play(&once); // same clip without restart continues
    CHECK(animator.IsFinished());
    animator.Play(&once, true);
    CHECK(!animator.IsFinished() && animator.GetFrameIndex() == 0);

    animator.Play(&run);
    animator.Update(1.0e6f); // pathological dt is bounded and keeps the clip looping
    CHECK(animator.GetFrame() != nullptr && !animator.IsFinished());
    Animation::AnimationClip invalid = MakeClip("bad", 1, true, 0.0f);
    animator.Play(&invalid);
    CHECK(animator.GetClip() == nullptr && animator.GetFrame() == nullptr);
}

// ENG-P1-005 (F06): a large step lands where many small steps do. The old
// shortcut reset to frame 0 but kept a frame-relative time (the audit probe:
// two 1 s frames, Update(1) then Update(10) returned frame 0 instead of 1).
ENGINE_TEST(gameplay, animator_large_steps_keep_the_loop_phase) {
    Animation::AnimationClip pair{"pair", {{{}, 1.0f}, {{}, 1.0f}}, true};
    Animation::SpriteAnimator probe;
    probe.Play(&pair);
    probe.Update(1.0f);
    probe.Update(10.0f);
    CHECK(probe.GetFrameIndex() == 1 && probe.GetLoopCount() == 5);

    // Varying (binary-exact) durations: one 37.5 s leap from a mid-frame start
    // and 300 steps of 0.125 s agree exactly on frame, time and loop count.
    Animation::AnimationClip varied{
        "varied", {{{}, 0.25f}, {{}, 0.5f}, {{}, 0.125f}, {{}, 1.0f}}, true};
    for (const float offset : {0.0f, 0.375f, 0.8125f}) {
        Animation::SpriteAnimator leap;
        Animation::SpriteAnimator steps;
        leap.Play(&varied);
        steps.Play(&varied);
        leap.Update(offset);
        steps.Update(offset);
        leap.Update(37.5f);
        for (int i = 0; i < 300; ++i) {
            steps.Update(0.125f);
        }
        CHECK(leap.GetFrameIndex() == steps.GetFrameIndex());
        CHECK(leap.GetFrameTime() == steps.GetFrameTime());
        CHECK(leap.GetLoopCount() == steps.GetLoopCount());
        CHECK(leap.GetLoopCount() == 20u);
    }

    // Huge finite deltas and speeds stay bounded; the loop counter saturates.
    Animation::SpriteAnimator huge;
    huge.Play(&varied);
    huge.SetSpeed(std::numeric_limits<float>::max());
    huge.Update(std::numeric_limits<float>::max());
    CHECK(huge.GetFrame() != nullptr && huge.GetFrameIndex() < varied.frames.size());
    CHECK(huge.GetLoopCount() == std::numeric_limits<std::uint32_t>::max());
    CHECK(std::isfinite(huge.GetFrameTime()));
    huge.Update(1.0f); // still saturated, never wraps to zero
    CHECK(huge.GetLoopCount() == std::numeric_limits<std::uint32_t>::max());
    Animation::AnimationClip once{"once", {{{}, 0.5f}, {{}, 0.5f}}, false};
    Animation::SpriteAnimator oneShot;
    oneShot.Play(&once);
    oneShot.SetSpeed(std::numeric_limits<float>::max());
    oneShot.Update(std::numeric_limits<float>::max());
    CHECK(oneShot.IsFinished() && oneShot.GetFrameIndex() == 1 && oneShot.GetLoopCount() == 1);
}

// ENG-P1-005 (F06): copies and moves of a running state machine own their
// clips and keep the playback cursor. Run under ASan, the uses after the
// original is destroyed would report a dangling clip.
ENGINE_TEST(gameplay, animation_state_machine_copies_own_their_clips) {
    using Machine = Animation::AnimationStateMachine;
    Animation::AnimationClip looping{"loop", {{{}, 1.0f}, {{}, 1.0f}}, true};
    Machine copy;
    Machine assigned;
    {
        Machine original;
        original.Start(original.AddState("s", looping));
        original.Update(1.25f);
        Machine local(original); // the audit probe: copy while running
        CHECK(local.GetAnimator().GetClip() != original.GetAnimator().GetClip());
        CHECK(local.GetAnimator().GetFrameIndex() == original.GetAnimator().GetFrameIndex());
        CHECK(local.GetAnimator().GetFrameTime() == original.GetAnimator().GetFrameTime());
        CHECK(local.GetAnimator().GetLoopCount() == original.GetAnimator().GetLoopCount());
        copy = local;
        assigned = original;
        CHECK(assigned.GetAnimator().GetClip() != original.GetAnimator().GetClip());
        const Machine &alias = assigned;
        assigned = alias; // self-assignment keeps a valid binding
        CHECK(assigned.GetFrame() == &assigned.GetAnimator().GetClip()->frames[1]);
    } // original and local are destroyed here
    REQUIRE(copy.GetFrame() != nullptr);
    CHECK(copy.GetAnimator().GetFrameIndex() == 1);
    CHECK(copy.GetFrame() == &copy.GetAnimator().GetClip()->frames[1]);
    copy.Update(1.0f);
    CHECK(copy.GetAnimator().GetFrameIndex() == 0 && copy.GetAnimator().GetLoopCount() == 1);
    assigned.Update(0.75f);
    CHECK(assigned.GetAnimator().GetFrameIndex() == 0);

    Machine moved(std::move(copy));
    CHECK(moved.GetFrame() == &moved.GetAnimator().GetClip()->frames[0]);
    CHECK(copy.GetFrame() == nullptr && copy.GetCurrentState() == Machine::kNoState);
    CHECK(copy.GetStateCount() == 0);
    Machine target;
    target = std::move(moved);
    CHECK(target.GetFrame() == &target.GetAnimator().GetClip()->frames[0]);
    CHECK(moved.GetFrame() == nullptr);
    target.Update(1.0f);
    CHECK(target.GetAnimator().GetFrameIndex() == 1);
    // A copied machine that never started has no clip.
    Machine idle;
    idle.AddState("idle", looping);
    const Machine idleCopy(idle);
    CHECK(idleCopy.GetFrame() == nullptr && idleCopy.GetStateCount() == 1);
}

ENGINE_TEST(gameplay, animation_state_machine_conditions_triggers_and_finish) {
    using Machine = Animation::AnimationStateMachine;
    Machine machine;
    const auto idle = machine.AddState("idle", MakeClip("idle", 2, true));
    const auto run = machine.AddState("run", MakeClip("run", 4, true));
    const auto jump = machine.AddState("jump", MakeClip("jump", 1, true));
    const auto hurt = machine.AddState("hurt", MakeClip("hurt", 3, false));
    machine.AddTransition(idle, run, {{"speed", Machine::Compare::Greater, 0.1f}});
    machine.AddTransition(run, idle, {{"speed", Machine::Compare::LessEqual, 0.1f}});
    machine.AddTransition(idle, jump, {{"grounded", Machine::Compare::Equal, 0.0f}});
    machine.AddTransition(run, jump, {{"grounded", Machine::Compare::Equal, 0.0f}});
    machine.AddTransition(jump, idle, {{"grounded", Machine::Compare::Equal, 1.0f}});
    machine.AddTransition(Machine::kAnyState, hurt, {{"hurt", Machine::Compare::Triggered, 0}});
    machine.AddTransition(hurt, idle, {}, true);

    machine.SetBool("grounded", true);
    machine.Start(idle);
    machine.Update(0.016f);
    CHECK(machine.GetCurrentStateName() == "idle");
    machine.SetFloat("speed", 120.0f);
    machine.Update(0.016f);
    CHECK(machine.GetCurrentState() == run);
    machine.SetBool("grounded", false);
    machine.Update(0.016f);
    CHECK(machine.GetCurrentState() == jump);
    machine.SetBool("grounded", true);
    machine.SetFloat("speed", 0.0f);
    machine.Update(0.016f);
    CHECK(machine.GetCurrentState() == idle);

    machine.SetTrigger("hurt"); // any-state transition wins and consumes the trigger
    machine.Update(0.016f);
    CHECK(machine.GetCurrentState() == hurt);
    machine.Update(0.1f);
    CHECK(machine.GetCurrentState() == hurt); // waits for the clip to finish
    machine.Update(0.3f);
    machine.Update(0.016f);
    CHECK(machine.GetCurrentState() == idle);
    machine.Update(0.016f);
    CHECK(machine.GetCurrentState() == idle); // trigger did not persist

    // States added after Start keep the active clip pointer valid.
    for (int i = 0; i < 40; ++i) {
        machine.AddState("extra" + std::to_string(i), MakeClip("x", 1, true));
    }
    machine.Update(0.05f);
    CHECK(machine.GetFrame() != nullptr && machine.GetFrame()->source.x == 0.0f);
    CHECK(machine.GetTransitionCount() == 5); // run, jump, idle, hurt, idle

    bool threw = false;
    try {
        machine.AddState("idle", MakeClip("dup", 1, true));
    } catch (const std::invalid_argument &) {
        threw = true;
    }
    CHECK(threw);
}

// ---------------------------------------------------------------------------
// Game-state stack
// ---------------------------------------------------------------------------

namespace {
struct LoggingState final : Gameplay::GameState {
    LoggingState(std::string name, std::vector<std::string> &log, bool overlay = false,
                 bool blocks = true)
        : m_Name(std::move(name)), m_Log(log), m_Overlay(overlay), m_Blocks(blocks) {}
    const char *GetName() const noexcept override { return m_Name.c_str(); }
    void OnEnter(Gameplay::GameStateStack &) override { m_Log.push_back(m_Name + ".enter"); }
    void OnExit(Gameplay::GameStateStack &) override { m_Log.push_back(m_Name + ".exit"); }
    void OnPause(Gameplay::GameStateStack &) override { m_Log.push_back(m_Name + ".pause"); }
    void OnResume(Gameplay::GameStateStack &) override { m_Log.push_back(m_Name + ".resume"); }
    void FixedUpdate(Gameplay::GameStateStack &stack, float) override {
        m_Log.push_back(m_Name + ".fixed");
        if (popSelf) {
            stack.Pop();
            m_Log.push_back(m_Name + ".still-alive");
        }
    }
    void Update(Gameplay::GameStateStack &, float) override { m_Log.push_back(m_Name + ".update"); }
    void Render(Gameplay::GameStateStack &) override { m_Log.push_back(m_Name + ".render"); }
    bool IsOverlay() const noexcept override { return m_Overlay; }
    bool BlocksUpdate() const noexcept override { return m_Blocks; }
    bool popSelf = false;

  private:
    std::string m_Name;
    std::vector<std::string> &m_Log;
    bool m_Overlay;
    bool m_Blocks;
};
} // namespace

ENGINE_TEST(gameplay, state_stack_deferred_hooks_and_layering) {
    std::vector<std::string> log;
    Gameplay::GameStateStack stack;
    stack.Push(std::make_unique<LoggingState>("play", log));
    CHECK(stack.IsEmpty()); // deferred
    stack.ApplyPending();
    CHECK(stack.GetSize() == 1 && log == std::vector<std::string>{"play.enter"});

    auto pause = std::make_unique<LoggingState>("pause", log, true, true);
    LoggingState *pauseRaw = pause.get();
    stack.Push(std::move(pause));
    log.clear();
    stack.FixedUpdate(0.016f);
    CHECK((log == std::vector<std::string>{"play.pause", "pause.enter", "pause.fixed"}));

    log.clear();
    stack.Render(); // overlay draws the state below first
    CHECK((log == std::vector<std::string>{"play.render", "pause.render"}));

    log.clear();
    pauseRaw->popSelf = true; // popping from inside its own update is deferred
    stack.FixedUpdate(0.016f);
    CHECK((log == std::vector<std::string>{"pause.fixed", "pause.still-alive", "pause.exit",
                                           "play.resume"}));
    CHECK(stack.GetSize() == 1);

    log.clear();
    stack.Push(std::make_unique<LoggingState>("hud", log, true, false));
    stack.Update(0.016f); // non-blocking state lets the one below update too
    CHECK(
        (log == std::vector<std::string>{"play.pause", "hud.enter", "hud.update", "play.update"}));

    log.clear();
    stack.Replace(std::make_unique<LoggingState>("menu", log));
    stack.ApplyPending();
    CHECK((log == std::vector<std::string>{"hud.exit", "menu.enter"}));
    CHECK(std::string(stack.GetTop()->GetName()) == "menu");

    log.clear();
    stack.Clear();
    stack.Push(std::make_unique<LoggingState>("title", log));
    stack.ApplyPending();
    CHECK((log == std::vector<std::string>{"menu.exit", "play.exit", "title.enter"}));
    CHECK(stack.GetSize() == 1);

    stack.Push(nullptr);
    stack.Pop();
    stack.Pop(); // popping an empty stack is harmless
    stack.ApplyPending();
    CHECK(stack.IsEmpty());
}

// ---------------------------------------------------------------------------
// Saves and checkpoints
// ---------------------------------------------------------------------------

ENGINE_TEST(gameplay, save_round_trip_all_types) {
    Gameplay::SaveData data;
    CHECK(data.SetInt("level", 2));
    CHECK(data.SetInt("big", 9007199254740993LL)); // not representable as a double
    CHECK(data.SetInt("min", INT64_MIN));
    CHECK(data.SetNumber("time", 12.345678901234567));
    CHECK(data.SetBool("music", false));
    CHECK(data.SetString("name", "Pip \"the\" \\ Hero\n\tnext \xC3\xA9"));
    CHECK(!data.SetNumber("nan", std::nan("")));
    CHECK(!data.SetInt("", 1));
    CHECK(!data.SetInt("bad\nkey", 1));

    const std::string text = Gameplay::SaveFile::Serialize(data);
    Gameplay::SaveData parsed;
    std::string error;
    CHECK(Gameplay::SaveFile::Parse(text, parsed, error) == Gameplay::SaveStatus::Ok);
    CHECK(parsed == data);
    CHECK(parsed.GetInt("big") == 9007199254740993LL);
    CHECK(parsed.GetInt("min") == INT64_MIN);
    CHECK(parsed.GetNumber("time") == 12.345678901234567);
    CHECK(parsed.GetString("name") == data.GetString("name"));
    CHECK(!parsed.GetBool("music", true));
    CHECK(parsed.GetInt("name", -7) == -7);               // type mismatch falls back
    CHECK(Gameplay::SaveFile::Serialize(parsed) == text); // canonical
}

ENGINE_TEST(gameplay, unicode_save_paths_and_diagnostics) {
    const auto directory = TempDirectory("unicode");
    const auto path = directory / std::filesystem::u8path(u8"\u6e2f \u00e9") /
                      std::filesystem::u8path(u8"\u8239.save");
    Gameplay::SaveData data;
    std::string error;
    REQUIRE(data.SetInt("credits", 41));
    REQUIRE(Gameplay::SaveFile::Write(path, data, error));
    REQUIRE(data.SetInt("credits", 42));
    REQUIRE(Gameplay::SaveFile::Write(path, data, error));

    Gameplay::SaveData loaded;
    REQUIRE(Gameplay::SaveFile::Read(path, loaded).Ok());
    CHECK(loaded.GetInt("credits") == 42);
    auto backup = path;
    backup += ".bak";
    REQUIRE(Gameplay::SaveFile::Read(backup, loaded).Ok());
    CHECK(loaded.GetInt("credits") == 41);

    // A failed read must report the native path in UTF-8 even on a non-UTF-8 Windows host.
    std::string bytes;
    CHECK(!Gameplay::ReadFile(path, bytes, error, 1));
    CHECK(error.find(path.u8string()) != std::string::npos);
    CHECK(Gameplay::SaveFile::Delete(path, error));
    CHECK(!std::filesystem::exists(path));
    CHECK(!std::filesystem::exists(backup));
    std::filesystem::remove_all(directory);
}

ENGINE_TEST(gameplay, default_save_directory_keeps_unicode_profiles) {
#if defined(_WIN32)
    // APPDATA is read as a wide string, so a profile outside the ANSI code page
    // (a non-ASCII user name) keeps its real name instead of '?'.
    wchar_t *previous = nullptr;
    std::size_t length = 0;
    REQUIRE(_wdupenv_s(&previous, &length, L"APPDATA") == 0);
    const std::wstring saved = previous != nullptr ? previous : L"";
    std::free(previous);
    const std::wstring profile = L"C:\\Users\\\u6e2f\u00e9\\AppData\\Roaming";
    REQUIRE(_wputenv_s(L"APPDATA", profile.c_str()) == 0);
    const std::filesystem::path directory = Gameplay::DefaultSaveDirectory("My Game");
    (void)_wputenv_s(L"APPDATA", saved.c_str()); // an empty value removes the variable
    CHECK(directory == std::filesystem::path(profile) / "My Game");
#elif !defined(__APPLE__)
    // POSIX paths are bytes: a UTF-8 XDG_DATA_HOME is used unchanged.
    const char *previous = std::getenv("XDG_DATA_HOME");
    const std::string saved = previous != nullptr ? previous : "";
    const bool hadPrevious = previous != nullptr;
    const std::string root = "/tmp/engine-xdg-\xe6\xb8\xaf";
    setenv("XDG_DATA_HOME", root.c_str(), 1);
    const std::filesystem::path directory = Gameplay::DefaultSaveDirectory("My Game");
    if (hadPrevious) {
        setenv("XDG_DATA_HOME", saved.c_str(), 1);
    } else {
        unsetenv("XDG_DATA_HOME");
    }
    CHECK(directory == std::filesystem::u8path(root) / "My Game");
#endif
}

ENGINE_TEST(gameplay, save_corruption_and_versions_are_detected) {
    Gameplay::SaveData data;
    data.SetInt("level", 1);
    data.SetString("checkpoint", "cp1");
    const std::string text = Gameplay::SaveFile::Serialize(data);
    Gameplay::SaveData out;
    std::string error;

    const auto corrupt = [&](std::string bad, const char *expected) {
        Gameplay::SaveData target;
        target.SetInt("stale", 1);
        CHECK(Gameplay::SaveFile::Parse(bad, target, error) == Gameplay::SaveStatus::Corrupt);
        CHECK(error.find(expected) != std::string::npos);
        CHECK(target.GetSize() == 0);
    };
    std::string edited = text;
    edited.replace(edited.find("\"1\""), 3, "\"9\"");
    corrupt(edited, "checksum");
    corrupt(text.substr(0, text.size() / 2), "not valid JSON");
    std::string typed = text;
    typed.replace(typed.find("\"1\""), 3, "1");
    corrupt(typed, "wrong type");
    std::string format = text;
    format.replace(format.find("GameEngine.Save"), 15, "GameEngine.Other");
    corrupt(format, "unknown format");
    std::string unversioned = text;
    unversioned.replace(unversioned.find("\"version\": 1"), 12, "\"version\": 0");
    corrupt(unversioned, "version");

    std::string newer = text;
    newer.replace(newer.find("\"version\": 1"), 12, "\"version\": 7");
    CHECK(Gameplay::SaveFile::Parse(newer, out, error) == Gameplay::SaveStatus::VersionTooNew);

    // Read() falls back to the backup when the primary is corrupt or missing.
    const auto directory = TempDirectory("corrupt");
    const auto path = directory / "slot0.save";
    Gameplay::SaveData first;
    first.SetInt("level", 1);
    Gameplay::SaveData second;
    second.SetInt("level", 2);
    REQUIRE(Gameplay::SaveFile::Write(path, first, error));
    REQUIRE(Gameplay::SaveFile::Write(path, second, error)); // backup now holds `first`
    Spit(path, Slurp(path).substr(0, 20));
    auto result = Gameplay::SaveFile::Read(path, out);
    CHECK(result.Ok() && result.fromBackup);
    CHECK(out == first);
    std::filesystem::remove(path);
    result = Gameplay::SaveFile::Read(path, out);
    CHECK(result.Ok() && result.fromBackup);

    // A newer primary is reported, never silently replaced by the old backup.
    Spit(path, newer);
    result = Gameplay::SaveFile::Read(path, out);
    CHECK(result.status == Gameplay::SaveStatus::VersionTooNew && out.GetSize() == 0);

    REQUIRE(Gameplay::SaveFile::Delete(path, error));
    result = Gameplay::SaveFile::Read(path, out);
    CHECK(result.status == Gameplay::SaveStatus::NotFound);
    std::filesystem::remove_all(directory);
}

ENGINE_TEST(gameplay, interrupted_save_preserves_previous_file) {
    const auto directory = TempDirectory("atomic");
    const auto path = directory / "nested" / "slot1.save";
    std::string error;
    Gameplay::SaveData v1;
    v1.SetInt("level", 1);
    Gameplay::SaveData v2;
    v2.SetInt("level", 2);
    Gameplay::SaveData v3;
    v3.SetInt("level", 3);
    REQUIRE(Gameplay::SaveFile::Write(path, v1, error)); // creates the directory
    const std::string original = Slurp(path);

    // Failure after the temp file is complete, before backup and rename.
    Engine::Testing::FailNextAtomicWrite(0, false);
    CHECK(!Gameplay::SaveFile::Write(path, v2, error));
    CHECK(error.find("before rename") != std::string::npos);
    CHECK(Slurp(path) == original);
    CHECK(!std::filesystem::exists(directory / "nested" / "slot1.save.tmp"));

    // Simulated crash after the backup copy: the temp file is left behind.
    Engine::Testing::FailNextAtomicWrite(1, true);
    CHECK(!Gameplay::SaveFile::Write(path, v3, error));
    CHECK(Slurp(path) == original);
    CHECK(std::filesystem::exists(directory / "nested" / "slot1.save.tmp"));
    Gameplay::SaveData loaded;
    auto result = Gameplay::SaveFile::Read(path, loaded);
    CHECK(result.Ok() && !result.fromBackup && loaded == v1); // stale temp ignored

    // The next successful write replaces the stale temp and keeps a backup.
    REQUIRE(Gameplay::SaveFile::Write(path, v3, error));
    result = Gameplay::SaveFile::Read(path, loaded);
    CHECK(result.Ok() && loaded == v3);
    CHECK(Slurp(directory / "nested" / "slot1.save.bak") == original);
    CHECK(!std::filesystem::exists(directory / "nested" / "slot1.save.tmp"));
    Engine::Testing::ResetAtomicWriteFailure();
    std::filesystem::remove_all(directory);
}

// ENG-P0-002 (F01): the audit's combined sequence. A corrupt primary is
// recovered from the backup, then the next write is interrupted after the
// backup step. The previous implementation copied the corrupt primary over the
// only good backup and both generations became unreadable.
ENGINE_TEST(gameplay, save_recovery_then_interrupted_write_keeps_a_generation) {
    const auto directory = TempDirectory("f01");
    const auto path = directory / "slot.json";
    std::string error;
    Gameplay::SaveData a;
    a.SetInt("n", 1);
    Gameplay::SaveData b;
    b.SetInt("n", 2);
    REQUIRE(Gameplay::SaveFile::Write(path, a, error));
    REQUIRE(Gameplay::SaveFile::Write(path, b, error));
    Spit(path, "broken");
    Gameplay::SaveData recovered;
    auto result = Gameplay::SaveFile::Read(path, recovered);
    REQUIRE(result.Ok() && result.fromBackup && recovered == a);

    for (const int stage : {0, 1, 2, 3, 4}) {
        for (const bool crash : {false, true}) {
            Engine::Testing::FailNextAtomicWrite(stage, crash);
            const bool written = Gameplay::SaveFile::Write(path, recovered, error);
            Engine::Testing::ResetAtomicWriteFailure();
            // Stage 2 (backup staged) is reached only when the primary is a valid
            // generation worth rotating; every other stage always fails the write.
            CHECK(stage == 2 || !written);
            Gameplay::SaveData reopened;
            result = Gameplay::SaveFile::Read(path, reopened);
            CHECK(result.Ok());
            CHECK(reopened == a);
        }
    }
    REQUIRE(Gameplay::SaveFile::Write(path, recovered, error));
    Gameplay::SaveData reopened;
    result = Gameplay::SaveFile::Read(path, reopened);
    CHECK(result.Ok() && !result.fromBackup && reopened == a);
    // The corrupt primary never became the backup: the backup still holds `a`.
    CHECK(Gameplay::SaveFile::Read(directory / "slot.json.bak", reopened).Ok() && reopened == a);
    std::filesystem::remove_all(directory);
}

// ENG-P0-002: every initial state (missing, valid, valid with backup, recovered
// from backup, backup only, corrupt with no backup) crossed with every fault
// stage, with and without a simulated crash, then a second faulted write after
// the first fault. After each fault the slot is reopened: it must yield the
// previous readable generation or the new one, and a later clean write must
// succeed and read back exactly.
ENGINE_TEST(gameplay, save_fault_matrix_always_leaves_a_valid_generation) {
    enum class Initial { Missing, Valid, ValidWithBackup, Recovered, BackupOnly, CorruptOnly };
    struct Fault {
        int stage;
        bool crash;
    };
    const Fault faults[] = {{-1, false}, {0, false}, {0, true},  {1, false}, {1, true},
                            {2, false},  {2, true},  {3, false}, {3, true},  {4, false}};
    const Fault followUps[] = {{-1, false}, {1, true}, {2, true}, {3, false}};
    Gameplay::SaveData g0;
    g0.SetInt("generation", 0);
    Gameplay::SaveData g1;
    g1.SetInt("generation", 1);
    Gameplay::SaveData g2;
    g2.SetInt("generation", 2);
    g2.SetString("note", "new");
    Gameplay::SaveData g3;
    g3.SetInt("generation", 3);

    int scenario = 0;
    for (const Initial initial : {Initial::Missing, Initial::Valid, Initial::ValidWithBackup,
                                  Initial::Recovered, Initial::BackupOnly, Initial::CorruptOnly}) {
        for (const Fault &first : faults) {
            for (const Fault &second : followUps) {
                const auto directory =
                    TempDirectory(("matrix" + std::to_string(scenario++)).c_str());
                const auto path = directory / "slot.save";
                std::string error;
                switch (initial) {
                case Initial::Missing:
                    break;
                case Initial::Valid:
                    REQUIRE(Gameplay::SaveFile::Write(path, g1, error));
                    break;
                case Initial::ValidWithBackup:
                    REQUIRE(Gameplay::SaveFile::Write(path, g0, error));
                    REQUIRE(Gameplay::SaveFile::Write(path, g1, error));
                    break;
                case Initial::Recovered:
                    REQUIRE(Gameplay::SaveFile::Write(path, g0, error));
                    REQUIRE(Gameplay::SaveFile::Write(path, g1, error));
                    Spit(path, Slurp(path).substr(0, 25));
                    break;
                case Initial::BackupOnly:
                    REQUIRE(Gameplay::SaveFile::Write(path, g0, error));
                    REQUIRE(Gameplay::SaveFile::Write(path, g1, error));
                    std::filesystem::remove(path);
                    break;
                case Initial::CorruptOnly:
                    Spit(path, "{\"format\":");
                    break;
                }
                Gameplay::SaveData before;
                const bool hadGeneration = Gameplay::SaveFile::Read(path, before).Ok();

                for (const Fault &fault : {first, second}) {
                    Gameplay::SaveData primary;
                    std::string parseError;
                    const bool rotates =
                        std::filesystem::exists(path) &&
                        Gameplay::SaveFile::Parse(Slurp(path), primary, parseError) ==
                            Gameplay::SaveStatus::Ok;
                    Engine::Testing::FailNextAtomicWrite(fault.stage, fault.crash);
                    const bool written = Gameplay::SaveFile::Write(path, g2, error);
                    Engine::Testing::ResetAtomicWriteFailure();
                    // The backup-staging stage exists only when a valid primary rotates.
                    const bool reached = fault.stage >= 0 && (fault.stage != 2 || rotates);
                    CHECK(written == !reached);
                    Gameplay::SaveData reopened;
                    const auto result = Gameplay::SaveFile::Read(path, reopened);
                    if (written || (reached && fault.stage == 4)) {
                        // Stage 4 fails after the rename: the new data is in place.
                        CHECK(result.Ok() && !result.fromBackup && reopened == g2);
                    } else if (hadGeneration) {
                        CHECK(result.Ok());
                        CHECK(reopened == before || reopened == g2);
                    }
                    if (result.Ok()) {
                        before = reopened;
                    }
                }
                REQUIRE(Gameplay::SaveFile::Write(path, g3, error));
                Gameplay::SaveData last;
                const auto result = Gameplay::SaveFile::Read(path, last);
                CHECK(result.Ok() && !result.fromBackup && last == g3);
                std::filesystem::remove_all(directory);
            }
        }
    }
}

// ENG-P0-002: a primary written by a newer version is never replaced, and the
// refusal happens before any file is written.
ENGINE_TEST(gameplay, save_refuses_to_replace_a_newer_primary) {
    const auto directory = TempDirectory("newer");
    const auto path = directory / "slot.save";
    Gameplay::SaveData data;
    data.SetInt("level", 1);
    std::string newer = Gameplay::SaveFile::Serialize(data);
    newer.replace(newer.find("\"version\": 1"), 12, "\"version\": 9");
    Spit(path, newer);
    std::string error;
    CHECK(!Gameplay::SaveFile::Write(path, data, error));
    CHECK(error.find("refusing") != std::string::npos);
    CHECK(Slurp(path) == newer);
    CHECK(!std::filesystem::exists(directory / "slot.save.tmp"));
    CHECK(!std::filesystem::exists(directory / "slot.save.bak"));
    // Generic atomic writes (bindings, recordings) have no format to check and
    // still replace the file, keeping the previous bytes as the backup.
    CHECK(Gameplay::WriteFileAtomic(path, "plain", error));
    CHECK(Slurp(path) == "plain");
    CHECK(Slurp(directory / "slot.save.bak") == newer);
    std::filesystem::remove_all(directory);
}

ENGINE_TEST(gameplay, checkpoint_tracker_and_save_directory) {
    Gameplay::CheckpointTracker tracker;
    tracker.Reset({16, 32});
    CHECK(!tracker.HasCheckpoint() && tracker.GetRespawn().x == 16.0f);
    CHECK(tracker.Activate("cp1", {100, 64}));
    CHECK(!tracker.Activate("cp1", {200, 64})); // same checkpoint again
    CHECK(!tracker.Activate("", {1, 1}));
    CHECK(tracker.GetRespawn().x == 100.0f);
    Gameplay::SaveData data;
    tracker.Store(data, "level1.checkpoint");
    Gameplay::CheckpointTracker restored;
    CHECK(restored.Restore(data, "level1.checkpoint"));
    CHECK(restored.GetId() == "cp1" && restored.GetRespawn().y == 64.0f);
    CHECK(!restored.Restore(data, "missing"));
    data.SetNumber("level1.checkpoint.x", 1.0e12);
    CHECK(!restored.Restore(data, "level1.checkpoint"));

#if !defined(_WIN32) && !defined(__APPLE__)
    const char *previous = std::getenv("XDG_DATA_HOME");
    const std::string saved = previous != nullptr ? previous : "";
    setenv("XDG_DATA_HOME", "/tmp/engine-xdg", 1);
    CHECK(Gameplay::DefaultSaveDirectory("My Game/../x") ==
          std::filesystem::path("/tmp/engine-xdg/My Game_.._x"));
    if (previous != nullptr) {
        setenv("XDG_DATA_HOME", saved.c_str(), 1);
    } else {
        unsetenv("XDG_DATA_HOME");
    }
#endif
}

// ---------------------------------------------------------------------------
// Camera follow
// ---------------------------------------------------------------------------

ENGINE_TEST(gameplay, camera_follow_dead_zone_bounds_and_transition) {
    Gameplay::CameraFollowSettings settings;
    settings.deadZone = {40, 20};
    settings.smoothing = 0; // snap for exact checks
    Gameplay::CameraFollow camera(settings);
    const Vec2 view{320, 180};
    camera.Snap({100, 100}, view);
    camera.Update({115, 105}, view, 0.016f); // inside the dead zone
    CHECK(camera.GetCentre().x == 100.0f && camera.GetCentre().y == 100.0f);
    camera.Update({150, 100}, view, 0.016f); // leaves by 30 on the right
    CHECK(Near(camera.GetCentre().x, 130.0f));
    camera.Update({60, 130}, view, 0.016f);
    CHECK(Near(camera.GetCentre().x, 80.0f) && Near(camera.GetCentre().y, 120.0f));

    camera.SetBounds({0, 0, 1000, 180});
    camera.Update({10, 90}, view, 0.016f);
    CHECK(Near(camera.GetCentre().x, 160.0f)); // left edge clamp
    CHECK(Near(camera.GetCentre().y, 90.0f));  // bounds height == view height
    camera.SetBounds({0, 0, 200, 100});        // smaller than the view on both axes
    camera.Update({500, 500}, view, 0.016f);
    CHECK(Near(camera.GetCentre().x, 100.0f) && Near(camera.GetCentre().y, 50.0f));

    // Smoothing converges toward a fixed desired centre independent of dt split.
    settings.smoothing = 8.0f;
    settings.clampToBounds = false;
    Gameplay::CameraFollow coarse(settings);
    Gameplay::CameraFollow fine(settings);
    coarse.Snap({0, 0}, view);
    fine.Snap({0, 0}, view);
    coarse.Update({500, 0}, view, 0.2f);
    for (int i = 0; i < 20; ++i) {
        fine.Update({500, 0}, view, 0.01f);
    }
    CHECK(Near(coarse.GetCentre().x, fine.GetCentre().x, 0.01f));
    CHECK(coarse.GetCentre().x > 0.0f && coarse.GetCentre().x < 480.0f);

    // Transition ignores the target, ends exactly, then follow resumes smoothly.
    camera.SetSettings(settings);
    camera.Snap({0, 0}, view);
    camera.TransitionTo({300, 0}, 1.0f, Gameplay::Easing::Linear);
    camera.Update({-999, 0}, view, 0.5f);
    CHECK(Near(camera.GetCentre().x, 150.0f) && camera.IsTransitioning());
    camera.Update({-999, 0}, view, 0.75f);
    CHECK(Near(camera.GetCentre().x, 300.0f) && !camera.IsTransitioning());
    camera.Update({300, 0}, view, 0.016f);
    CHECK(Near(camera.GetCentre().x, 300.0f));
    CHECK(Near(Gameplay::ApplyEasing(Gameplay::Easing::SmoothStep, 0.5f), 0.5f));
    CHECK(Near(Gameplay::ApplyEasing(Gameplay::Easing::EaseOutCubic, 1.0f), 1.0f));
    camera.Update({std::nanf(""), 0}, view, 0.016f); // ignored
    CHECK(std::isfinite(camera.GetCentre().x));
}

// ---------------------------------------------------------------------------
// UI
// ---------------------------------------------------------------------------

ENGINE_TEST(gameplay, ui_spatial_navigation_activation_and_pointer) {
    UI::Canvas canvas;
    canvas.AddPanel({80, 40, 160, 120});
    const auto title = canvas.AddLabel({80, 44, 160, 12}, "MENU", UI::TextAlign::Center);
    const auto play = canvas.AddButton({100, 60, 120, 16}, "PLAY");
    const auto options = canvas.AddButton({100, 80, 120, 16}, "OPTIONS");
    const auto quit = canvas.AddButton({100, 100, 120, 16}, "QUIT");
    const auto side = canvas.AddButton({230, 80, 40, 16}, ">");
    CHECK(!canvas.IsFocusable(title));

    UI::NavigationInput input;
    input.down = true;
    auto result = canvas.Update(input); // first input focuses without moving/activating
    CHECK(canvas.GetFocus() == play && result.focusChanged && result.activated == 0);
    result = canvas.Update(input);
    CHECK(canvas.GetFocus() == options);
    input = {};
    input.right = true;
    canvas.Update(input);
    CHECK(canvas.GetFocus() == side);
    input = {};
    input.left = true;
    canvas.Update(input);
    CHECK(canvas.GetFocus() == options);
    input = {};
    input.down = true;
    canvas.Update(input);
    CHECK(canvas.GetFocus() == quit);
    canvas.Update(input); // wraps to the top of the column
    CHECK(canvas.GetFocus() == play);
    canvas.SetWrapNavigation(false);
    input = {};
    input.up = true;
    canvas.Update(input);
    CHECK(canvas.GetFocus() == play);
    canvas.SetWrapNavigation(true);

    canvas.SetEnabled(options, false); // disabled widgets are skipped
    input = {};
    input.down = true;
    canvas.Update(input);
    CHECK(canvas.GetFocus() == quit);
    canvas.SetEnabled(options, true);
    canvas.SetNeighbors(quit, 0, side, 0, 0); // explicit override wins
    canvas.Update(input);
    CHECK(canvas.GetFocus() == side);

    input = {};
    input.confirm = true;
    result = canvas.Update(input);
    CHECK(result.activated == side);
    input = {};
    input.cancel = true;
    CHECK(canvas.Update(input).cancelled);

    // Pointer: hover focuses; press+release over the same button activates.
    input = {};
    input.pointerActive = true;
    input.pointer = {150, 68};
    canvas.Update(input);
    CHECK(canvas.GetFocus() == play);
    input.pointerPressed = true;
    CHECK(canvas.Update(input).activated == 0);
    input.pointerPressed = false;
    input.pointerReleased = true;
    input.pointer = {150, 88}; // released over another button: no activation
    CHECK(canvas.Update(input).activated == 0);
    input.pointerReleased = false;
    input.pointerPressed = true;
    canvas.Update(input);
    input.pointerPressed = false;
    input.pointerReleased = true;
    CHECK(canvas.Update(input).activated == options);

    canvas.SetVisible(options, false);
    CHECK(canvas.GetFocus() == 0);
    CHECK(canvas.SetText(title, "PAUSED") && canvas.Get(title)->text == "PAUSED");
    const auto bar = canvas.AddProgressBar({0, 0, 10, 2}, 3.0f);
    CHECK(canvas.Get(bar)->value == 1.0f);
    canvas.Clear();
    CHECK(canvas.GetWidgets().empty() && canvas.GetFocus() == 0);
    CHECK(canvas.AddLabel({}, "x") > bar); // ids are never reused
}

namespace {
// Menu driven end to end: fake keyboard/gamepad events -> InputSystem ->
// ActionMap (ProcessInput) -> ActionLatch -> FixedUpdate -> UI::Canvas.
struct MenuApp final : Application {
    explicit MenuApp(const Config &config) : Application(config) {
        up = actions.AddAction("ui_up", ActionType::Button);
        down = actions.AddAction("ui_down", ActionType::Button, 0.25f);
        confirm = actions.AddAction("ui_confirm", ActionType::Button);
        actions.AddBinding(up, InputBinding::FromKey(Key::Up));
        actions.AddBinding(up, InputBinding::FromGamepadButton(GamepadButton::DpadUp));
        actions.AddBinding(down, InputBinding::FromKey(Key::Down));
        actions.AddBinding(down, InputBinding::FromGamepadAxis(GamepadAxis::LeftY, 1.0f));
        actions.AddBinding(confirm, InputBinding::FromKey(Key::Enter));
        actions.AddBinding(confirm, InputBinding::FromGamepadButton(GamepadButton::A));
        play = canvas.AddButton({0, 0, 50, 10}, "PLAY");
        options = canvas.AddButton({0, 20, 50, 10}, "OPTIONS");
        quit = canvas.AddButton({0, 40, 50, 10}, "QUIT");
        canvas.SetFocus(play);
    }
    void ProcessInput(float) override {
        latch.Push(actions.Update(GetInputSystem()));
        order.push_back('p');
    }
    void FixedUpdate(float) override {
        order.push_back('f');
        const ActionFrame frame = latch.Consume();
        UI::NavigationInput input;
        input.up = frame.WasPressed(up);
        input.down = frame.WasPressed(down);
        input.confirm = frame.WasPressed(confirm);
        const auto result = canvas.Update(input);
        focusTrace.push_back(canvas.GetFocus());
        if (result.activated != 0) {
            activated.push_back(result.activated);
            if (result.activated == quit) {
                Close();
            }
        }
    }
    void Update(float) override {
        order.push_back('u');
        if (++frames > 400) {
            Close();
        }
    }
    ActionMap actions;
    ActionLatch latch;
    UI::Canvas canvas;
    ActionId up = 0, down = 0, confirm = 0;
    UI::WidgetId play = 0, options = 0, quit = 0;
    std::vector<UI::WidgetId> focusTrace;
    std::vector<UI::WidgetId> activated;
    std::string order;
    int frames = 0;
};
} // namespace

ENGINE_TEST(gameplay, ui_navigation_through_fake_platform) {
    Fake::Reset();
    Fake::step = 1.0 / 60.0; // float-rounded delta exceeds 1/60: one tick per frame
    Fake::pads[2].present = true;
    Config config;
    config.createOpenGLContext = false;
    MenuApp app(config);
    int frame = 0;
    Window &window = app.GetWindow();
    Fake::poll = [&] {
        ++frame;
        switch (frame) {
        case 2:
            Fake::Key(window, GLFW_KEY_DOWN, GLFW_PRESS); // play -> options
            break;
        case 3:
            Fake::Key(window, GLFW_KEY_DOWN, GLFW_RELEASE);
            break;
        case 5: // stick inside the dead zone: no move
            Fake::pads[2].state.axes[GLFW_GAMEPAD_AXIS_LEFT_Y] = 0.2f;
            break;
        case 6: // stick pushed down: options -> quit
            Fake::pads[2].state.axes[GLFW_GAMEPAD_AXIS_LEFT_Y] = 0.95f;
            break;
        case 7:
            Fake::pads[2].state.axes[GLFW_GAMEPAD_AXIS_LEFT_Y] = 0.0f;
            break;
        case 8: // d-pad up: quit -> options
            Fake::pads[2].state.buttons[GLFW_GAMEPAD_BUTTON_DPAD_UP] = GLFW_PRESS;
            break;
        case 9:
            Fake::pads[2].state.buttons[GLFW_GAMEPAD_BUTTON_DPAD_UP] = GLFW_RELEASE;
            break;
        case 10: // Enter tapped inside one frame activates options
            Fake::Key(window, GLFW_KEY_ENTER, GLFW_PRESS);
            Fake::Key(window, GLFW_KEY_ENTER, GLFW_RELEASE);
            break;
        case 12:
            Fake::Key(window, GLFW_KEY_DOWN, GLFW_PRESS); // options -> quit
            break;
        case 13:
            Fake::Key(window, GLFW_KEY_DOWN, GLFW_RELEASE);
            Fake::pads[2].state.buttons[GLFW_GAMEPAD_BUTTON_A] = GLFW_PRESS; // activates quit
            break;
        default:
            break;
        }
    };
    app.Run();
    Fake::Reset();

    REQUIRE(app.focusTrace.size() >= 13);
    CHECK(app.focusTrace[0] == app.play);
    CHECK(app.focusTrace[1] == app.options); // frame 2 key press
    CHECK(app.focusTrace[4] == app.options); // frame 5 dead-zone stick
    CHECK(app.focusTrace[5] == app.quit);    // frame 6 stick
    CHECK(app.focusTrace[7] == app.options); // frame 8 d-pad
    CHECK(app.focusTrace[11] == app.quit);   // frame 12
    CHECK((app.activated == std::vector<UI::WidgetId>{app.options, app.quit}));
    CHECK(app.frames == 12); // closed during frame 13's tick, before Update
    // ProcessInput precedes the frame's fixed tick, which precedes Update.
    CHECK(app.order.substr(0, 9) == "pfupfupfu");
}

// ---------------------------------------------------------------------------
// Particles
// ---------------------------------------------------------------------------

ENGINE_TEST(gameplay, particles_deterministic_bounded_and_allocation_free) {
    Render2D::ParticleSettings settings;
    settings.capacity = 64;
    settings.emissionRate = 100.0f;
    settings.lifetimeMin = 0.5f;
    settings.lifetimeMax = 0.5f;
    Render2D::ParticleEmitter a(settings, 42);
    Render2D::ParticleEmitter b(settings, 42);
    Render2D::ParticleEmitter c(settings, 43);
    for (auto *emitter : {&a, &b, &c}) {
        emitter->SetPosition({10, 20});
        emitter->Burst(10);
    }
    CHECK(a.GetLiveCount() == 10);
    CHECK(a.GetParticles()[3].velocity.x == b.GetParticles()[3].velocity.x);
    CHECK(a.GetParticles()[3].velocity.x != c.GetParticles()[3].velocity.x);

    a.SetEmitting(true);
    const std::size_t before = Probe::allocations;
    for (int i = 0; i < 6; ++i) {
        a.Update(0.1f); // 10 continuous spawns per update
    }
    a.Burst(1000); // beyond capacity: dropped, never allocated
    CHECK(Probe::allocations == before);
    CHECK(a.GetLiveCount() == 64);
    CHECK(a.GetDroppedCount() > 0);
    a.SetEmitting(false);
    for (int i = 0; i < 10; ++i) {
        a.Update(0.1f);
    }
    CHECK(a.GetLiveCount() == 0); // every particle expires after 0.5 s
    a.Update(std::nanf(""));
    a.Update(-1.0f);

    bool threw = false;
    try {
        settings.capacity = 0;
        Render2D::ParticleEmitter invalid(settings);
    } catch (const std::invalid_argument &) {
        threw = true;
    }
    CHECK(threw);
}

ENGINE_TEST(gameplay, process_input_skipped_on_paused_frames) {
    Fake::Reset();
    struct PausedApp final : Application {
        explicit PausedApp(const Config &config) : Application(config) {}
        void ProcessInput(float) override { ++inputs; }
        void Update(float) override {
            if (++updates == 3) {
                Close();
            }
        }
        int inputs = 0, updates = 0;
    };
    Config config;
    config.createOpenGLContext = false;
    config.pauseWhenUnfocused = true;
    PausedApp app(config);
    int frame = 0;
    Fake::poll = [&] {
        ++frame;
        Fake::focused = frame < 2 || frame > 4; // frames 2-4 unfocused
    };
    app.Run();
    Fake::Reset();
    CHECK(app.updates == 3);
    CHECK(app.inputs == 3);
    CHECK(frame == 6);
}
