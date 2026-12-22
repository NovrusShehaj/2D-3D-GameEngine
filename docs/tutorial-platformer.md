# Tutorial: a minimal platformer

This tutorial builds a small, complete platformer with GameEngine: a character
that runs and jumps across a tile level with a gap and a staircase, a follow
camera, keyboard and gamepad controls, and a goal. It takes about 150 lines.

The finished program is
[`samples/TutorialPlatformer/main.cpp`](../samples/TutorialPlatformer/main.cpp)
and is built with the other samples. Every code block below is copied from
that file; the `tutorial-snippets` test fails if they drift apart, so what you
read here is what compiles. For the full-size game (menus, saves, enemies,
audio, animation) see `samples/Platformer2D` and the
[API overview](api-overview.md).

Prerequisites: a working build from the [getting-started guide](getting-started.md).

## 1. Run the finished program

```sh
cmake --build --preset debug --target TutorialPlatformer
./build/debug/TutorialPlatformer
```

Arrow keys (or the left stick) move, Space (or gamepad A) jumps, Escape quits.
Reach the yellow trigger on the right. Falling into the gap restarts you.
`--frames 60` runs 60 frames and exits, which is how CI smoke-tests it.

## 2. Includes

The program uses the application loop, input actions, the 2D collision world
and character controller, a follow camera, and the 2D renderer.

<!-- snippet: includes -->
```cpp
#include "Engine/Core/Application.hpp"
#include "Engine/Gameplay/CameraFollow.hpp"
#include "Engine/Gameplay/CharacterController.hpp"
#include "Engine/Input/ActionMap.hpp"
#include "Engine/Physics2D/World.hpp"
#include "Engine/Render/RenderDevice.hpp"
#include "Engine/Render2D/Camera2D.hpp"
#include "Engine/Render2D/DebugDraw.hpp"
#include "Engine/Render2D/SpriteBatch.hpp"
#include "Engine/Render2D/Tilemap.hpp"

#include <iostream>
#include <memory>
#include <string>
```

## 3. Input actions instead of keys

Gameplay reads *actions*, not keys, so players can rebind them and gamepads
work without extra code. `move` is an axis: Left contributes -1, Right +1, and
the gamepad stick its (dead-zoned) value. Action ids are dense indices in the
order the actions are added.

<!-- snippet: actions -->
```cpp
enum : ActionId { Move, Jump, Quit };

void BindDefaults(ActionMap &actions) {
    actions.AddAction("move", ActionType::Axis);
    actions.AddAction("jump", ActionType::Button);
    actions.AddAction("quit", ActionType::Button);
    actions.SetBindings(Move, {InputBinding::FromKey(Key::Left, -1.0f),
                               InputBinding::FromKey(Key::Right, 1.0f),
                               InputBinding::FromGamepadAxis(GamepadAxis::LeftX)});
    actions.SetBindings(Jump, {InputBinding::FromKey(Key::Space),
                               InputBinding::FromGamepadButton(GamepadButton::A)});
    actions.SetBindings(Quit, {InputBinding::FromKey(Key::Escape)});
}
```

`ActionMap::SaveBindings()` / `LoadBindings()` persist rebinding; the full game
uses them for its controls menu.

## 4. Build the level

`Initialize()` runs once after the window and GL context exist. It creates the
renderer, a 320x180 virtual camera (scaled to the window with letterboxing),
and the level. `World::AddTileGrid` turns every non-empty tile into a solid
collider. The goal is a *trigger* collider: it never blocks movement, it only
reports enter/exit events. The player is an ordinary 10x14 collider driven by a
kinematic `CharacterController` (gravity, coyote time, jump buffering, variable
jump height).

<!-- snippet: level -->
```cpp
    void Initialize() override {
        m_Device = std::make_unique<Render::RenderDevice>(GetWindow());
        if (!m_Batch.Create(*m_Device) || !m_Draw.Create()) {
            throw std::runtime_error("renderer initialization failed");
        }
        m_Camera.SetVirtualResolution(320.0f, 180.0f);

        // A 60x12 tile level: a floor with one gap and a few steps.
        Render2D::Tilemap map;
        map.width = 60;
        map.height = 12;
        map.tileWidth = 16;
        map.tileHeight = 16;
        map.tilesetColumns = 1;
        map.tilesetRows = 1;
        map.tiles.assign(static_cast<std::size_t>(map.width * map.height), 0);
        for (int x = 0; x < map.width; ++x) {
            if (x < 20 || x > 23) {
                map.SetTile(x, 11, 1); // floor, with a gap at 20-23
            }
        }
        for (int step = 0; step < 3; ++step) {
            for (int y = 10 - step; y <= 10; ++y) {
                map.SetTile(30 + step, y, 1); // a three-step staircase
            }
        }
        m_World.AddTileGrid(map);
        m_Goal = m_World.Add({{56.0f * 16.0f, 8.0f * 16.0f, 16.0f, 48.0f}, {}, true});
        m_Player = m_World.Add({{32.0f, 150.0f, 10.0f, 14.0f}});
        m_Controller = std::make_unique<Gameplay::CharacterController>(m_Player);

        Gameplay::CameraFollowSettings follow;
        follow.bounds = {0.0f, 0.0f, 60.0f * 16.0f, 12.0f * 16.0f};
        follow.clampToBounds = true;
        m_Follow.SetSettings(follow);
        m_Follow.Snap({37.0f, 164.0f}, {320.0f, 180.0f});
    }
```

In a real game the level comes from a Tiled map (`Render2D::TiledLoader`), as
in `samples/Platformer2D`.

## 5. Read input once per frame

The application loop calls `ProcessInput` once per rendered frame, after input
events are polled and before the frame's fixed simulation steps. Evaluating the
action map there means the simulation sees this frame's input with no extra
frame of latency. `ActionLatch` hands each press/release edge to exactly one
fixed tick, even when a frame runs zero or several ticks.

<!-- snippet: input -->
```cpp
    void ProcessInput(float) override { m_Latch.Push(m_Actions.Update(GetInputSystem())); }
```

## 6. Simulate at a fixed rate

`FixedUpdate` runs at 60 Hz regardless of the display rate, so jumps are the
same height on every machine. Each tick consumes one `ActionFrame`, steps the
controller inside `BeginStep`/`EndStep` (which produce trigger events), checks
the goal, restarts the player after a fall, and moves the camera. Because the
simulation only reads the consumed `ActionFrame`, recording those frames
(`ActionRecording`) replays a run exactly.

<!-- snippet: simulation -->
```cpp
    void FixedUpdate(float dt) override {
        const ActionFrame input = m_Latch.Consume();
        if (input.WasPressed(Quit)) {
            Close();
        }
        Gameplay::CharacterInput command;
        command.horizontal = input.GetValue(Move);
        command.jumpPressed = input.WasPressed(Jump);
        command.jumpHeld = input.IsDown(Jump);

        m_World.BeginStep();
        m_Controller->Step(m_World, command, dt);
        m_World.EndStep();

        for (const Physics2D::TriggerEvent &event : m_World.GetTriggerEvents()) {
            if (event.entered && (event.first == m_Goal || event.second == m_Goal)) {
                std::cout << "Goal reached!\n";
                Close();
            }
        }
        const Rect body = m_World.Get(m_Player)->bounds;
        if (body.y > 12.0f * 16.0f + 64.0f) { // fell into the gap: start again
            m_World.Remove(m_Player);
            m_Player = m_World.Add({{32.0f, 150.0f, 10.0f, 14.0f}});
            m_Controller = std::make_unique<Gameplay::CharacterController>(m_Player);
        }
        m_Follow.Update({body.x + 5.0f, body.Bottom()}, {320.0f, 180.0f}, dt);
    }
```

A body that starts a move overlapping a solid is rejected by the world, which
is why the restart removes and re-adds the player at a clear spot instead of
teleporting it.

## 7. Draw

`Render` tells the camera the framebuffer size (for letterboxing), applies the
follow camera, and draws the colliders with `World::Draw` plus a filled
rectangle for the player. `SpriteBatch` groups everything into as few draw
calls as possible.

<!-- snippet: render -->
```cpp
    void Render() override {
        m_Camera.SetWindowSize(static_cast<int>(GetFramebufferWidth()),
                               static_cast<int>(GetFramebufferHeight()));
        m_Follow.Apply(m_Camera);
        m_Device->Clear({0.35f, 0.6f, 0.85f, 1.0f});
        m_Batch.Begin(m_Camera);
        m_World.Draw(m_Draw, m_Batch); // collider debug view
        m_Draw.Rectangle(m_Batch, m_World.Get(m_Player)->bounds, {1.0f, 0.8f, 0.3f, 1.0f}, 1.0f,
                         true);
        m_Batch.End();
    }
```

To draw sprites instead, load a texture through `Assets::AssetManager`, call
`SetTextureFilter(Render::TextureFilter::Nearest)` first for pixel art, and use
`SpriteBatch::Draw` with source rectangles from the atlas.

## 8. Shut down in order

GPU objects must be destroyed while the window (and its GL context) still
exists. `Shutdown` runs before the application destroys the window.

<!-- snippet: shutdown -->
```cpp
    void Shutdown() override {
        m_Draw.Destroy();
        m_Batch.Destroy();
        m_Device.reset(); // GPU objects first, while the window still exists
    }
```

## 9. Main

`Run()` executes Initialize, the frame loop, and Shutdown, and rethrows the
first exception after cleaning up native resources.

<!-- snippet: main -->
```cpp
int main(int argc, char **argv) {
    try {
        const int frames = argc == 3 && std::string(argv[1]) == "--frames" ? std::stoi(argv[2]) : 0;
        MiniPlatformer game(frames);
        game.Run();
        return 0;
    } catch (const std::exception &error) {
        std::cerr << "TutorialPlatformer: " << error.what() << '\n';
        return 1;
    }
}
```

## Next steps

`samples/Platformer2D` grows this skeleton into a shippable game. In order of
usefulness:

- **States**: `Gameplay::GameStateStack` for title, play, pause, and results screens.
- **UI**: `UI::Canvas` + `UI::UIRenderer` for menus and a HUD with gamepad focus navigation.
- **Saving**: `Gameplay::SaveFile` (versioned, checksummed, atomic writes) and `CheckpointTracker`.
- **Animation**: `Animation::AnimationStateMachine` driven by the controller's velocity and grounding.
- **Content**: Tiled maps, sprite atlases, and audio through `Assets::AssetManager` and `Audio::AudioSystem`.
- **Testing**: record `ActionFrame`s with `ActionRecording` and replay them in a test to keep the game deterministic.
