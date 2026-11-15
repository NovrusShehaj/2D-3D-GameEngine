// InputTest.cpp
// TEST-001 + INPUT-001/002/003: deterministic input regressions.
// Failing-before history: Keyboard/Mouse Update overwrote previous state so
// JUST_* edges were unreachable; Application never updated input; scroll was
// overwritten instead of accumulated; text input was unbounded char-truncating.
#include "Engine/Input/Gamepad.hpp"
#include "Engine/Input/InputSystem.hpp"
#include "Engine/Input/Keyboard.hpp"
#include "Engine/Input/Mouse.hpp"

#include "TestFramework.hpp"

#include <GLFW/glfw3.h>

#include <cstdint>
#include <string>
#include <vector>

namespace {
struct GlfwContext {
    GlfwContext() { m_Ok = glfwInit() == GLFW_TRUE; }
    ~GlfwContext() {
        if (m_Ok) {
            glfwTerminate();
        }
    }
    bool m_Ok = false;
};

// Drive one full input frame exactly as Application does.
void PumpFrame(Engine::InputSystem &input) {
    input.BeginFrame();
    input.Update();
}
} // namespace

ENGINE_TEST(input, keyboard_press_hold_release_edges) {
    Engine::Keyboard kb;
    CHECK(!kb.IsKeyPressed(GLFW_KEY_SPACE));

    kb.SetKeyState(GLFW_KEY_SPACE, GLFW_PRESS);
    CHECK(kb.IsKeyPressed(GLFW_KEY_SPACE));     // Held includes first frame.
    CHECK(kb.IsKeyJustPressed(GLFW_KEY_SPACE)); // Edge visible same frame.

    kb.BeginFrame(); // Expiring without new events keeps held, drops edges.
    kb.Update();
    CHECK(kb.IsKeyPressed(GLFW_KEY_SPACE));
    CHECK(!kb.IsKeyJustPressed(GLFW_KEY_SPACE)); // No edge persists beyond frame.

    kb.SetKeyState(GLFW_KEY_SPACE, GLFW_RELEASE);
    CHECK(!kb.IsKeyPressed(GLFW_KEY_SPACE));
    CHECK(kb.IsKeyJustReleased(GLFW_KEY_SPACE));

    kb.BeginFrame();
    kb.Update();
    CHECK(!kb.IsKeyJustReleased(GLFW_KEY_SPACE));
    CHECK(!kb.IsKeyPressed(GLFW_KEY_SPACE));
}

ENGINE_TEST(input, keyboard_same_frame_tap) {
    Engine::Keyboard kb;
    kb.SetKeyState(GLFW_KEY_A, GLFW_PRESS);
    kb.SetKeyState(GLFW_KEY_A, GLFW_RELEASE); // Tap within one poll batch.
    CHECK(kb.IsKeyJustPressed(GLFW_KEY_A));   // Press edge represented (INPUT-001).
    CHECK(kb.IsKeyJustReleased(GLFW_KEY_A));
    CHECK(!kb.IsKeyPressed(GLFW_KEY_A)); // Not held after the tap.
    kb.BeginFrame();
    kb.Update();
    CHECK(!kb.IsKeyJustPressed(GLFW_KEY_A)); // Edge gone exactly one frame later.
    CHECK(!kb.IsKeyJustReleased(GLFW_KEY_A));
}

ENGINE_TEST(input, keyboard_repeat_does_not_retrigger_edge) {
    Engine::Keyboard kb;
    kb.SetKeyState(GLFW_KEY_B, GLFW_PRESS);
    kb.SetKeyState(GLFW_KEY_B, GLFW_REPEAT); // INPUT-001: repeats keep edges exact.
    CHECK(kb.IsKeyPressed(GLFW_KEY_B));
    CHECK(kb.IsKeyJustPressed(GLFW_KEY_B));
    CHECK(!kb.IsKeyJustReleased(GLFW_KEY_B));
}

ENGINE_TEST(input, keyboard_invalid_indices_rejected) {
    Engine::Keyboard kb;
    CHECK_NOTHROW(kb.SetKeyState(-1, GLFW_PRESS));
    CHECK_NOTHROW(kb.SetKeyState(512, GLFW_PRESS));
    CHECK_NOTHROW(kb.SetKeyState(99999, GLFW_RELEASE));
    CHECK(!kb.IsKeyPressed(-1));
    CHECK(!kb.IsKeyPressed(512));
    CHECK(!kb.IsKeyPressed(99999));
    CHECK(kb.GetKeyState(-1) == Engine::Keyboard::RELEASED);
}

ENGINE_TEST(input, keyboard_focus_loss_releases_all) {
    Engine::Keyboard kb;
    kb.SetKeyState(GLFW_KEY_LEFT, GLFW_PRESS);
    kb.SetKeyState(GLFW_KEY_RIGHT, GLFW_PRESS);
    CHECK(kb.IsKeyPressed(GLFW_KEY_LEFT));
    kb.OnFocusLost(); // INPUT-001: deterministic focus-loss reset.
    CHECK(!kb.IsKeyPressed(GLFW_KEY_LEFT));
    CHECK(!kb.IsKeyPressed(GLFW_KEY_RIGHT));
    CHECK(!kb.IsKeyJustPressed(GLFW_KEY_LEFT));
}

ENGINE_TEST(input, keyboard_text_ascii_and_multibyte_utf8) {
    Engine::Keyboard kb;
    kb.StartTextInput();
    CHECK(kb.IsTextInputEnabled());

    kb.AppendTextInput(static_cast<unsigned int>('A')); // ASCII
    kb.AppendTextInput(0xE9u);                          // é: 2-byte UTF-8
    kb.AppendTextInput(0x1F600u);                       // supplementary plane: 4 bytes

    const std::string text(kb.GetTextInput().data(), kb.GetTextInput().size());
    CHECK(text.size() == 7); // 1 + 2 + 4
    CHECK(text == std::string("A\xC3\xA9\xF0\x9F\x98\x80", 7));
    CHECK(!kb.TextOverflowed());
    CHECK(!kb.TextHadInvalidScalar());
}

ENGINE_TEST(input, keyboard_text_invalid_scalars_recorded) {
    Engine::Keyboard kb;
    kb.StartTextInput();
    kb.AppendTextInput(0xD800u); // UTF-16 surrogate: invalid scalar.
    CHECK(kb.TextHadInvalidScalar());
    CHECK(kb.GetTextInput().empty());
    kb.ClearTextInput();
    CHECK(!kb.TextHadInvalidScalar());
    kb.AppendTextInput(0x110000u); // Beyond U+10FFFF: invalid.
    CHECK(kb.TextHadInvalidScalar());
    CHECK(kb.GetTextInput().empty());
}

ENGINE_TEST(input, keyboard_text_overflow_bounded) {
    Engine::Keyboard kb;
    kb.StartTextInput();
    for (std::size_t i = 0; i <= Engine::Keyboard::kMaxTextInput; ++i) {
        kb.AppendTextInput(static_cast<unsigned int>('x'));
    }
    // INPUT-003: strictly bounded buffer with observable overflow flag.
    CHECK(kb.GetTextInput().size() == Engine::Keyboard::kMaxTextInput);
    CHECK(kb.TextOverflowed());
}

ENGINE_TEST(input, keyboard_text_disabled_and_clear) {
    Engine::Keyboard kb;
    kb.AppendTextInput(static_cast<unsigned int>('z')); // Disabled: rejected.
    CHECK(kb.GetTextInput().empty());

    kb.StartTextInput();
    kb.AppendTextInput(static_cast<unsigned int>('h'));
    kb.ClearTextInput();
    CHECK(kb.GetTextInput().empty());
    kb.StopTextInput();
    CHECK(!kb.IsTextInputEnabled());
    kb.AppendTextInput(static_cast<unsigned int>('i')); // Disabled again.
    CHECK(kb.GetTextInput().empty());
}

ENGINE_TEST(input, mouse_button_edges) {
    GlfwContext glfw;
    REQUIRE(glfw.m_Ok);
    Engine::Mouse mouse(nullptr); // State-machine tests need no window.

    CHECK(!mouse.IsButtonPressed(GLFW_MOUSE_BUTTON_LEFT));
    mouse.SetButtonState(GLFW_MOUSE_BUTTON_LEFT, GLFW_PRESS);
    CHECK(mouse.IsButtonPressed(GLFW_MOUSE_BUTTON_LEFT));
    CHECK(mouse.IsButtonJustPressed(GLFW_MOUSE_BUTTON_LEFT));
    mouse.BeginFrame();
    mouse.EndFrame();
    CHECK(mouse.IsButtonPressed(GLFW_MOUSE_BUTTON_LEFT));
    CHECK(!mouse.IsButtonJustPressed(GLFW_MOUSE_BUTTON_LEFT));

    mouse.SetButtonState(GLFW_MOUSE_BUTTON_LEFT, GLFW_RELEASE);
    CHECK(mouse.IsButtonJustReleased(GLFW_MOUSE_BUTTON_LEFT));
    mouse.BeginFrame();
    mouse.EndFrame();
    CHECK(!mouse.IsButtonJustReleased(GLFW_MOUSE_BUTTON_LEFT));
}

ENGINE_TEST(input, mouse_scroll_accumulates_and_resets_once) {
    GlfwContext glfw;
    REQUIRE(glfw.m_Ok);
    Engine::Mouse mouse(nullptr);

    // INPUT-001 regression: multiple scroll events in one frame accumulate
    // (old code overwrote, keeping only the last event).
    mouse.SetScrollOffset(1.0, 2.0);
    mouse.SetScrollOffset(-0.5, 1.0);
    mouse.BeginFrame(); // Not strictly needed for scroll, but matches usage.
    mouse.EndFrame();
    CHECK(mouse.GetScrollDelta().x == 0.5f);
    CHECK(mouse.GetScrollDelta().y == 3.0f);

    // Next idle frame: scroll reset exactly once, no leakage.
    mouse.BeginFrame();
    mouse.EndFrame();
    CHECK(mouse.GetScrollDelta().x == 0.0f);
    CHECK(mouse.GetScrollDelta().y == 0.0f);
}

ENGINE_TEST(input, mouse_position_delta_and_idle_frames) {
    GlfwContext glfw;
    REQUIRE(glfw.m_Ok);
    Engine::Mouse mouse(nullptr); // Initial position sampled at construction.

    mouse.BeginFrame();
    mouse.SetCursorPosition(100.0, 50.0);
    mouse.EndFrame();
    CHECK(mouse.GetPosition().x == 100.0f);
    CHECK(mouse.GetPosition().y == 50.0f);
    CHECK(mouse.GetPositionDelta().x == 100.0f); // From the initial sample.
    CHECK(mouse.GetPositionDelta().y == 50.0f);

    // Two successive idle frames: zero delta, no edge/scroll residue.
    mouse.BeginFrame();
    mouse.EndFrame();
    CHECK(mouse.GetPositionDelta().x == 0.0f);
    CHECK(mouse.GetPositionDelta().y == 0.0f);
    mouse.BeginFrame();
    mouse.EndFrame();
    CHECK(mouse.GetPositionDelta().x == 0.0f);
    CHECK(mouse.GetPositionDelta().y == 0.0f);
}

ENGINE_TEST(input, mouse_invalid_button_rejected) {
    GlfwContext glfw;
    REQUIRE(glfw.m_Ok);
    Engine::Mouse mouse(nullptr);
    CHECK_NOTHROW(mouse.SetButtonState(-1, GLFW_PRESS));
    CHECK_NOTHROW(mouse.SetButtonState(8, GLFW_PRESS));
    CHECK(!mouse.IsButtonPressed(-1));
    CHECK(!mouse.IsButtonPressed(8));
    CHECK(mouse.GetButtonState(99) == Engine::Mouse::RELEASED);
}

ENGINE_TEST(input, mouse_cursor_mode_targets_owning_window) {
    GlfwContext glfw;
    REQUIRE(glfw.m_Ok);
    glfwWindowHint(GLFW_CLIENT_API, GLFW_NO_API);
    GLFWwindow *window = glfwCreateWindow(64, 64, "input-test", nullptr, nullptr);
    REQUIRE(window != nullptr);

    Engine::Mouse mouse(window); // INPUT-001: owned-window cursor mode.
    CHECK_NOTHROW(mouse.SetCursorMode(GLFW_CURSOR_HIDDEN));
    CHECK(glfwGetInputMode(window, GLFW_CURSOR) == GLFW_CURSOR_HIDDEN);
    mouse.BeginFrame();
    mouse.EndFrame();
    CHECK(mouse.GetPositionDelta().x == 0.0f);
    CHECK_NOTHROW(mouse.SetCursorMode(GLFW_CURSOR_NORMAL));
    glfwDestroyWindow(window);
    // Post-destruction use of the borrowed pointer is UB by contract, so
    // only no-crash behavior with a live window is verified here.
}

ENGINE_TEST(input, gamepad_absent_contract) {
    GlfwContext glfw;
    REQUIRE(glfw.m_Ok);
    // Null platform presents no joysticks: the absence contract must hold
    // without exceptions or stale state (INPUT-002).
    Engine::Gamepad pad(GLFW_JOYSTICK_LAST);
    CHECK(!pad.IsConnected());
    CHECK(pad.GetName().empty());
    CHECK(pad.GetAxis(GLFW_GAMEPAD_AXIS_LEFT_X) == 0.0f);
    CHECK(!pad.IsButtonPressed(GLFW_GAMEPAD_BUTTON_A));
    CHECK(!pad.IsButtonJustPressed(GLFW_GAMEPAD_BUTTON_A));
    pad.Update();
    CHECK(!pad.IsConnected());
}

ENGINE_TEST(input, input_system_null_lookups) {
    GlfwContext glfw;
    REQUIRE(glfw.m_Ok);
    glfwWindowHint(GLFW_CLIENT_API, GLFW_NO_API);
    GLFWwindow *window = glfwCreateWindow(64, 64, "input-system-test", nullptr, nullptr);
    REQUIRE(window != nullptr);

    {
        Engine::InputSystem input(window);
        CHECK(input.GetConnectedGamepadCount() == 0);
        CHECK(input.GetGamepad(0) == nullptr);  // No throw on absence.
        CHECK(input.GetGamepad(-1) == nullptr); // Invalid ID: nullptr.
        CHECK(input.GetGamepad(9999) == nullptr);
        CHECK(input.GetFirstGamepad() == nullptr); // INPUT-002 first-connected.
        PumpFrame(input);                          // BeginFrame/Update without events: no crash.
        CHECK(!input.GetKeyboard().IsKeyPressed(GLFW_KEY_SPACE));
    }
    glfwDestroyWindow(window);
}

ENGINE_TEST(input, input_system_single_owner) {
    GlfwContext glfw;
    REQUIRE(glfw.m_Ok);
    glfwWindowHint(GLFW_CLIENT_API, GLFW_NO_API);
    GLFWwindow *window = glfwCreateWindow(64, 64, "input-single-owner", nullptr, nullptr);
    REQUIRE(window != nullptr);

    {
        Engine::InputSystem first(window);
        bool secondThrew = false;
        try {
            Engine::InputSystem second(window); // Global joystick callback.
            (void)second;
        } catch (const std::exception &) {
            secondThrew = true;
        }
        CHECK(secondThrew);
    }
    // After destruction the owner slot is free again (LIFE-001 detach).
    {
        Engine::InputSystem again(window);
        PumpFrame(again);
    }
    glfwDestroyWindow(window);
}

#include "AllocationProbe.hpp"
ENGINE_TEST(input, text_allocation_failure_is_contained_and_frame_expires) {
    Engine::Keyboard kb;
    kb.StartTextInput();
    Probe::failAfter = 0;
    kb.AppendTextInput(0x1F600);
    Probe::failAfter = -1;
    CHECK(kb.TextOverflowed());
    CHECK(kb.GetTextInput().empty());
    kb.BeginFrame();
    CHECK(!kb.TextOverflowed());
    kb.AppendTextInput(0x20AC);
    CHECK(kb.GetTextInput().size() == 3);
    kb.BeginFrame();
    CHECK(kb.GetTextInput().empty());
}

ENGINE_TEST(input, mouse_tap_focus_and_multiple_motion) {
    Engine::Mouse mouse(nullptr);
    mouse.BeginFrame();
    mouse.SetButtonState(0, GLFW_PRESS);
    mouse.SetButtonState(0, GLFW_RELEASE);
    CHECK(mouse.IsButtonJustPressed(0));
    CHECK(mouse.IsButtonJustReleased(0));
    CHECK(!mouse.IsButtonPressed(0));
    mouse.SetCursorPosition(1, 2);
    mouse.SetCursorPosition(4, 8);
    mouse.SetScrollOffset(1, 2);
    mouse.EndFrame();
    CHECK(mouse.GetPositionDelta().x == 4);
    mouse.OnFocusLost();
    mouse.EndFrame();
    CHECK(mouse.GetPositionDelta().x == 0);
    CHECK(mouse.GetScrollDelta().y == 0);
    CHECK(!mouse.IsButtonJustPressed(0));
    mouse.BeginFrame();
    mouse.EndFrame();
    mouse.BeginFrame();
    mouse.EndFrame();
    CHECK(mouse.GetPositionDelta().x == 0);
}
