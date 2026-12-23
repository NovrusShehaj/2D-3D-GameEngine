# Tutorial: a third-person 3D scene

This tutorial builds a small 3D program with GameEngine: an animated
third-person character on a lit, shadowed floor, a crate the character pushes
around with physics, a follow camera, keyboard and gamepad controls, and a
trigger that lights a lamp and plays a positional sound. It takes about 200
lines.

The finished program is
[`samples/Tutorial3D/main.cpp`](../samples/Tutorial3D/main.cpp) and is built
with the other samples. Every code block below is copied from that file; the
`tutorial-snippets` test fails if they drift apart, so what you read here is
what compiles. The full-size game built from the same pieces is
`samples/Scene3D` (Lantern Yard: menus, HUD, saves, a physics puzzle, replays);
see [Scene3D](#next-steps) below and the [API overview](api-overview.md).

Prerequisites: a working build from the [getting-started guide](getting-started.md).
The tutorial borrows the character model and a sound from the Lantern Yard
content in `samples/Scene3D/assets`.

## 1. Run the finished program

```sh
cmake --build --preset debug --target Tutorial3D
./build/debug/Tutorial3D
```

WASD (or the left stick) moves, Space (or gamepad A) jumps, Escape quits. Walk
into the crate to push it; walk to the post on the left to light its lamp.
`--frames 60` runs 60 frames and exits, which is how CI smoke-tests it.

## 2. Includes

The program uses the application loop, input actions, assets (glTF and audio),
3D physics, skeletal animation, spatial audio and the 3D renderer.

<!-- snippet: includes -->
```cpp
#include "Engine/Animation/SkeletalAnimation.hpp"
#include "Engine/Assets/AssetManager.hpp"
#include "Engine/Audio/AudioSystem.hpp"
#include "Engine/Core/Application.hpp"
#include "Engine/Input/ActionMap.hpp"
#include "Engine/Physics3D/World.hpp"
#include "Engine/Render3D/Renderer3D.hpp"

#include <cmath>
#include <iostream>
#include <memory>
#include <string>
```

## 3. Input actions

Gameplay reads *actions*, not keys, so gamepads work without extra code and
players could rebind them. Two axes carry movement: `move_x` (A = -1, D = +1)
and `move_y` (W = +1, S = -1). The left stick's Y axis points down, so it is
bound with a scale of -1 to make "up" mean forward.

<!-- snippet: actions -->
```cpp
enum : ActionId { MoveX, MoveY, Jump, Quit };

void BindDefaults(ActionMap &actions) {
    actions.AddAction("move_x", ActionType::Axis);
    actions.AddAction("move_y", ActionType::Axis);
    actions.AddAction("jump", ActionType::Button);
    actions.AddAction("quit", ActionType::Button);
    actions.SetBindings(MoveX,
                        {InputBinding::FromKey(Key::A, -1.0f), InputBinding::FromKey(Key::D, 1.0f),
                         InputBinding::FromGamepadAxis(GamepadAxis::LeftX)});
    actions.SetBindings(MoveY,
                        {InputBinding::FromKey(Key::W, 1.0f), InputBinding::FromKey(Key::S, -1.0f),
                         InputBinding::FromGamepadAxis(GamepadAxis::LeftY, -1.0f)});
    actions.SetBindings(Jump, {InputBinding::FromKey(Key::Space),
                               InputBinding::FromGamepadButton(GamepadButton::A)});
    actions.SetBindings(Quit, {InputBinding::FromKey(Key::Escape)});
}
```

## 4. Geometry without an art pipeline

Models normally come from glTF files (`Render3D::GltfLoader`). For blockout
geometry you can fill `Render3D::ModelData` yourself: here, a unit cube with
one PBR material. One `Model` is shared by every box; the transform's scale
gives each instance its size. An emissive colour makes the lamp glow (bloom
picks it up).

<!-- snippet: box -->
```cpp
// A unit cube with one material; Transform scale gives each box its size.
Render3D::ModelData Box(Render::Color color, Vec3 emissive = {}) {
    Render3D::ModelData data;
    Render3D::MeshData mesh;
    const Vec3 normals[] = {{1, 0, 0}, {-1, 0, 0}, {0, 1, 0}, {0, -1, 0}, {0, 0, 1}, {0, 0, -1}};
    for (const Vec3 n : normals) {
        // Two in-plane axes for this face, ordered so the winding faces outward.
        const Vec3 u = std::fabs(n.y) > 0.5f ? Vec3{1, 0, 0} : Vec3{0, 1, 0};
        const Vec3 v = Cross(n, u);
        const auto start = static_cast<std::uint32_t>(mesh.vertices.size());
        const float corners[4][2] = {{-1, -1}, {1, -1}, {1, 1}, {-1, 1}};
        for (const auto &[a, b] : corners) {
            Render3D::Vertex vertex;
            vertex.position = n * 0.5f + u * (0.5f * a) + v * (0.5f * b);
            vertex.normal = n;
            mesh.vertices.push_back(vertex);
        }
        mesh.indices.insert(mesh.indices.end(),
                            {start, start + 1, start + 2, start, start + 2, start + 3});
    }
    data.meshes.push_back(mesh);
    Render3D::Material material;
    material.baseColor = color;
    material.emissive = emissive;
    material.metallic = 0.0f;
    material.roughness = 0.7f;
    data.materials.push_back(material);
    return data;
}
```

## 5. Load assets and build the world

`Initialize` runs once the window and OpenGL context exist, so GPU objects
(`Model`, `Renderer3D`) are created here. The glTF loader is CPU-only: it fills
`ModelData` with meshes, materials, the skeleton (`rig`) and animation clips;
`Model` uploads it.

Physics uses metres with +Y up. The floor is a static box, the crate a dynamic
box with a mass, and the player a capsule character controller
(`AddCharacter`) whose position is the capsule centre, 0.9 m above the feet.
Jolt's character pushes dynamic bodies it walks into, so the crate needs no
extra code.

The animation state machine blends from `idle` to `walk` when the `speed`
parameter rises above 0.2 and back when it falls. Audio uses the null mixer
so the tutorial runs anywhere; pass `false` to `AudioSystem` to use the
default output device.

<!-- snippet: initialize -->
```cpp
void Initialize() override {
    BindDefaults(m_Actions);
    m_Assets = std::make_unique<Assets::AssetManager>(nullptr, TUTORIAL3D_ASSET_ROOT);
    std::string error;
    if (!Render3D::GltfLoader::Load(*m_Assets, "scene3d/models/humanoid.gltf", m_Character,
                                    error)) {
        throw std::runtime_error(error);
    }
    m_Hero = std::make_unique<Render3D::Model>(m_Character);
    m_Stone = std::make_unique<Render3D::Model>(Box({0.55f, 0.53f, 0.50f, 1}));
    m_Wood = std::make_unique<Render3D::Model>(Box({0.58f, 0.38f, 0.20f, 1}));
    m_Lamp = std::make_unique<Render3D::Model>(Box({1, 0.8f, 0.4f, 1}, {6, 4, 1.5f}));
    m_Renderer = std::make_unique<Render3D::Renderer3D>(1280, 720);

    // Physics: a static floor, a dynamic crate and the player's capsule.
    Physics3D::BodyDesc floor;
    floor.shape.halfExtents = {10, 0.5f, 10};
    floor.pose.position = {0, -0.5f, 0};
    m_World.AddBody(floor);
    Physics3D::BodyDesc crate;
    crate.shape.halfExtents = {0.5f, 0.5f, 0.5f};
    crate.pose.position = {2, 0.5f, -2};
    crate.motion = Physics3D::Motion::Dynamic;
    crate.mass = 6;
    m_Crate = m_World.AddBody(crate);
    m_Player = m_World.AddCharacter({{0, 0.9f, 3}, {}});

    // Animation: idle <-> walk driven by the "speed" parameter.
    using Transition = Animation::AnimationTransition;
    m_Animation = std::make_unique<Animation::SkeletalStateMachine>(
        m_Character.rig, m_Character.clips,
        std::vector<Animation::AnimationState>{{"idle", 0}, {"walk", 1}},
        std::vector<Transition>{
            {"idle", "walk", "speed", Transition::Comparison::Greater, 0.2f},
            {"walk", "idle", "speed", Transition::Comparison::Less, 0.2f}},
        "idle");

    m_Audio = std::make_unique<Audio::AudioSystem>(true); // null mixer: no device needed
    m_Chime = m_Assets->Load<Assets::AudioAsset>("scene3d/audio/chime.wav");
}
```

## 6. Simulate at a fixed rate

`ProcessInput` turns this frame's keys into an `ActionFrame` and latches it, so
a press is never lost when a frame runs no fixed tick:

```cpp
    void ProcessInput(float) override { m_Latch.Push(m_Actions.Update(GetInputSystem())); }
```

`FixedUpdate` runs at 60 Hz regardless of the display rate. Each tick consumes
one `ActionFrame`, gives the character a horizontal velocity (and a jump on the
press edge), steps the physics world, faces the character along its motion,
advances the animation, and checks the trigger. Because the simulation reads
only the consumed `ActionFrame`, recording those frames with `ActionRecording`
replays a run bit for bit; that is how Lantern Yard's tests work.

<!-- snippet: simulate -->
```cpp
void FixedUpdate(float dt) override {
    const ActionFrame input = m_Latch.Consume();
    if (input.WasPressed(Quit)) {
        Close();
    }
    // Camera looks toward -Z, so "forward" (W) is -Z and "right" (D) is +X.
    const Vec3 velocity = Vec3{input.GetValue(MoveX), 0, -input.GetValue(MoveY)} * 3.5f;
    m_World.SetCharacterInput(m_Player, velocity, input.WasPressed(Jump));
    m_World.Step();
    m_Speed = std::sqrt(velocity.x * velocity.x + velocity.z * velocity.z);
    if (m_Speed > 0.1f) {
        m_Yaw = std::atan2(velocity.x, velocity.z);
    }
    m_Animation->SetParameter("speed", m_Speed);
    m_Animation->Update(dt);

    // A trigger: standing within 1.2 m of the lamp post lights it once.
    const Vec3 feet = m_World.GetCharacterPose(m_Player).position - Vec3{0, 0.9f, 0};
    const Vec3 toLamp = feet - kLampPost;
    if (!m_Lit && toLamp.x * toLamp.x + toLamp.z * toLamp.z < 1.2f * 1.2f) {
        m_Lit = true;
        m_Audio->PlaySpatial(*m_Assets->Get(m_Chime), {kLampPost, 1, 30});
        std::cout << "lamp lit\n";
    }
    m_Audio->Mix(800); // the null mixer advances only when asked
    m_Audio->CollectFinished();
}
```

A trigger can be as simple as a distance test, as here. For volumes that should
react to physics props (Lantern Yard's pressure plate), query the world with
`Physics3D::World::Overlap(shape, pose)`, which returns the overlapping bodies.

## 7. Draw

`Render` may run several times per fixed tick (or not at all), so it reads
*interpolated* poses: `GetCharacterPose(id, alpha)` and `Interpolate(body,
alpha)` blend the previous and current physics states, which keeps motion
smooth at any refresh rate. The renderer is resized to the framebuffer, the
camera follows from behind and above, and every model contributes instances;
skinned models also take the current pose. `Render` draws into an internal
HDR target (shadows, lighting, bloom, tone mapping, FXAA) and `Present` copies
the result to the window.

<!-- snippet: render -->
```cpp
void Render() override {
    const float alpha = GetInterpolationAlpha();
    const int width = static_cast<int>(GetFramebufferWidth());
    const int height = static_cast<int>(GetFramebufferHeight());
    if (width <= 0 || height <= 0) {
        return;
    }
    if (m_Renderer->GetWidth() != width || m_Renderer->GetHeight() != height) {
        m_Renderer->Resize(width, height);
    }
    const Vec3 feet = m_World.GetCharacterPose(m_Player, alpha).position - Vec3{0, 0.9f, 0};
    m_Camera.aspect = static_cast<float>(width) / static_cast<float>(height);
    m_Camera.target = feet + Vec3{0, 1.2f, 0};
    m_Camera.position = feet + Vec3{0, 3.5f, 6.0f}; // follow from behind and above

    std::vector<Render3D::Instance> items;
    const auto add = [&items](const Render3D::Model &model, Mat4 transform,
                              const Animation::Pose *pose = nullptr) {
        const auto draws = model.Instances(transform, pose);
        items.insert(items.end(), draws.begin(), draws.end());
    };
    add(*m_Stone, TRS({0, -0.5f, 0}, {}, {20, 1, 20}));
    const Physics3D::Pose crate = m_World.Interpolate(m_Crate, alpha);
    add(*m_Wood, TRS(crate.position, crate.rotation));
    add(*m_Stone, TRS(kLampPost + Vec3{0, 0.6f, 0}, {}, {0.3f, 1.2f, 0.3f}));
    if (m_Lit) {
        add(*m_Lamp, TRS(kLampPost + Vec3{0, 1.4f, 0}, {}, {0.4f, 0.4f, 0.4f}));
    }
    const Quaternion facing{0, std::sin(m_Yaw / 2), 0, std::cos(m_Yaw / 2)};
    add(*m_Hero, TRS(feet, facing), &m_Animation->GetAnimator().GetPose());

    Render3D::Lighting lighting;
    lighting.sun.direction = {-0.5f, -1.0f, -0.4f};
    if (m_Lit) {
        lighting.points.push_back({kLampPost + Vec3{0, 1.6f, 0}, {1, 0.75f, 0.4f}, 12, 8});
    }
    m_Renderer->Render(m_Camera, items, lighting);
    m_Renderer->Present(width, height);
}
```

`Renderer3D::Render` returns `FrameStatistics` (draw calls, triangles, culled
instances, CPU and asynchronous GPU milliseconds) if you want an on-screen
readout; the DevUI overlay shows them in developer builds.

## 8. Shut down in order

GPU objects must be destroyed while the window (and its GL context) still
exists, and voices and assets before the systems that own them. `Shutdown`
runs before the application destroys the window.

<!-- snippet: shutdown -->
```cpp
void Shutdown() override {
    m_Audio->Shutdown();
    m_Assets->Shutdown();
    m_World.Shutdown();
    m_Hero.reset();
    m_Stone.reset();
    m_Wood.reset();
    m_Lamp.reset();
    m_Renderer.reset(); // GPU objects go first, while the window still exists
}
```

## 9. Main

`Run()` executes Initialize, the frame loop and Shutdown, and rethrows the
first exception after cleaning up native resources.

<!-- snippet: main -->
```cpp
int main(int argc, char **argv) {
    try {
        const int frames = argc == 3 && std::string(argv[1]) == "--frames" ? std::stoi(argv[2]) : 0;
        Tutorial tutorial(frames);
        tutorial.Run();
        return 0;
    } catch (const std::exception &exception) {
        std::cerr << "fatal: " << exception.what() << '\n';
        return 1;
    }
}
```

## Next steps

`samples/Scene3D` (Lantern Yard) grows this skeleton into a complete game:

- **Level data**: the level is a scene JSON file (`Tag` + `Transform3D`
  entities; the tag names the kind: `wall`, `crate`, `lantern:A`, ...). Edit it
  in any editor or in the DevUI inspector; developer builds hot-reload it.
  Run with `--asset-root samples/Scene3D/assets` to edit the source copy
  instead of the build directory's copy.
- **Camera**: a third-person orbit camera turned with Q/E or the right stick,
  kept out of walls with `World::RayCast`.
- **States and UI**: `Gameplay::GameStateStack` for title, play, pause and
  victory; `UI::Canvas` + `UI::UIRenderer` for menus and the HUD over the 3D view.
- **Saving**: `Gameplay::SaveFile` checkpoints (lanterns lit, gate, position).
- **Lighting**: point lights for lit lanterns, a spot light over the exit, a
  procedural sky passed to `Renderer3D::SetEnvironment` for image-based light.
- **Testing**: an autopilot records an `ActionRecording`; a headless test
  replays it through the fake platform and checks the logical outcome and
  identical gameplay hashes at 30, 60, 144 and 1000 rendered frames per second.
  Exact recorded hashes cover raw physics floats, so the metadata hash is
  owner-host evidence checked only with `--exact-hash`.
- **Developer tools**: configure with `-DENGINE_BUILD_DEVUI=ON` (or the `devui`
  preset) and press F1 in the game; see [developer tools](devtools.md).
