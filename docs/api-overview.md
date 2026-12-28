# API overview

This page maps the public headers under `include/Engine/` to what they are for
and the rules they share. Read the contracts (ownership, threading, error behaviour) before using a class. For guided
introductions see the [2D tutorial](tutorial-platformer.md) and the
[3D tutorial](tutorial-3d.md); for complete games see `samples/Platformer2D`
(Lumen Leap) and `samples/Scene3D` (Lantern Yard).

## Shared rules

- **Threading:** everything is main-thread only unless a header says otherwise.
  The job pool, CPU asset decoders, Jolt and audio have workers. Logger calls and immutable archive reads are thread-safe; cache, scene, Lua, streaming publication and GPU operations remain owner-thread confined.
- **Ownership:** classes that own native or GPU resources are non-copyable and
  release them in their destructor or an explicit `Destroy()`/`Shutdown()`.
  GPU objects must be destroyed while the window's GL context exists, which is
  why `Application::Shutdown()` runs before the window is destroyed.
- **Errors:** construction failures throw (`std::invalid_argument`,
  `std::runtime_error`, `std::bad_alloc`). Runtime operations that can fail on
  bad data (loading, parsing, saving) return `false` or a status and fill an
  error string; loaders substitute logged placeholders instead of crashing.
  Nothing throws across a platform/audio callback.
- **Coordinates:** 2D world space is Y-down in world units (the samples use
  16-unit tiles). `Rect` is `{x, y, width, height}` with half-open containment.
  3D space is Y-up in metres; `Quaternion` is `{x, y, z, w}`.
- **Determinism:** fixed-step simulation code is built with
  `-ffp-contract=off` (GCC/Clang) to support stable simulation. Recorded fixtures are checked across local compilers/render rates; this does not promise bit-identical results on arbitrary platforms.
- **Versions:** while in `0.x`, breaking changes are listed with migration
  notes in [CHANGELOG](../CHANGELOG.md).

## Application and platform

| Header | Purpose |
| --- | --- |
| `Core/Application.hpp` | Owns the window, input, and memory service; runs `Initialize` → frame loop → `Shutdown`. Hooks per frame: `ProcessInput(dt)` (after input polling, before fixed steps), `FixedUpdate(fixedDt)` (60 Hz accumulator), `Update(dt)`, `Render()`; `OnWindowEvent()` for resize/focus/close. |
| `Core/SimulationHost.hpp`, `Input/ActionFrame.hpp` | Standalone fixed-step scheduling and action snapshots for callers without a window. Link `GameEngine::Simulation`. |
| `Core/Log.hpp` | Level-filtered logging with a pluggable sink; `ENGINE_ASSERT` (debug) and `ENGINE_VERIFY` (always) abort with file/line and a stack trace where supported. |
| `Platform/Window.hpp` | Engine-owned window and GL context; event queue; content scale. |
| `Memory/*.hpp` | Linear (per-frame scratch arena, reset every frame) and pool allocators behind the `Memory` service. |
| `Math/Vec2.hpp`, `Rect.hpp`, `Mat4.hpp` | Small engine math types used by the public API. |

## Input

| Header | Purpose |
| --- | --- |
| `Input/InputSystem.hpp`, `Keyboard.hpp`, `Mouse.hpp`, `Gamepad.hpp`, `InputCodes.hpp` | Device state with per-frame press/release edges; stable gamepad slots; engine key/button/axis enums. |
| `Input/ActionMap.hpp` | Named Button/Axis actions bound to keys, mouse buttons, gamepad buttons, or gamepad axis halves; per-action dead zones; runtime rebinding (`BeginRebind`); versioned JSON binding files (`SaveBindings`/`LoadBindings`, transactional). `ActionLatch` hands each edge to exactly one fixed tick. |
| `Input/ActionRecording.hpp` | Run-length encoded per-tick `ActionFrame` recordings for replays, demos, and deterministic tests. |
| `Input/InputNames.hpp` | Stable text names for input codes (binding files, prompts). |

Typical loop: `ProcessInput` → `latch.Push(actions.Update(GetInputSystem()))`;
`FixedUpdate` → `const ActionFrame input = latch.Consume();`.

## Rendering

| Header | Purpose |
| --- | --- |
| `Render/RenderDevice.hpp` and RAII `Shader`, `VertexBuffer`, `IndexBuffer`, `Texture2D`, `Framebuffer` | OpenGL 3.3 device, state, draw submission, counters, `GetLiveResourceCount()` for leak checks. |
| `Render2D/Camera2D.hpp` | Virtual resolution with aspect-preserving, optionally integer, scaling (letterboxing). Position is the view centre. |
| `Render2D/SpriteBatch.hpp`, `TextureAtlas.hpp` | Painter-ordered sprites with adjacent compatible draws batched together. Nearest-filtered textures get a 1/64-texel UV inset so atlas neighbours never bleed. |
| `Render2D/Tilemap.hpp`, `TiledMap.hpp` | Chunked static tilemaps; Tiled JSON import (orthogonal, embedded tileset, tile and object layers). |
| `Render2D/TextRenderer.hpp`, `DebugDraw.hpp` | Built-in 8x8 bitmap font; lines, rectangles, and text for debugging and simple UI. |
| `Render2D/ParticleEmitter.hpp` | Fixed-capacity, seeded (deterministic) CPU particles drawn through `SpriteBatch`. |

## 3D

| Header | Purpose |
| --- | --- |
| `Render3D/Renderer3D.hpp`, `Model.hpp`, `Camera3D.hpp` | PBR forward renderer: cascaded directional and spot shadows, up to 8 point and 4 spot lights, image-based lighting (`SetEnvironment`), bloom, tone mapping, FXAA, frustum culling and instancing, GPU skinning. `Render` returns `FrameStatistics` (draws, triangles, culling, CPU and asynchronous GPU ms); `Present` copies to the window. `GltfLoader` fills CPU `ModelData` (meshes, materials, rig, clips); `Model` uploads it. Details: [3D rendering](render3d.md). |
| `Physics3D/World.hpp` | Jolt-backed rigid bodies (box, sphere, capsule, cylinder, convex hull, static mesh, heightfield), static/kinematic/dynamic motion, layers, constraints, `CharacterVirtual` controller (slopes, steps, jump, pushing), ray/shape casts and overlap queries, interpolation and Transform3D sync, debug lines. Details: [3D physics and animation](physics-animation3d.md). |
| `Animation/SkeletalAnimation.hpp` | Rigs, clips, `Animator` (cross-fades, root motion), `SkeletalStateMachine` (parameter-driven transitions), pose blending for interpolation. |
| `Audio/AudioSystem.hpp` | `PlaySpatial`/`SetSpatial`/`SetListener` for positional voices. |
| `Scene/Components.hpp` | `Transform3D` and `Hierarchy` with `Scene::GetWorldTransform`; scene JSON v2. |

## Developer tools

| Header | Purpose |
| --- | --- |
| `Core/Profiler.hpp` | `ENGINE_PROFILE_SCOPE("Name")` CPU scopes; the application loop is instrumented. |
| `Core/LogHistory.hpp` | Bounded, thread-safe in-memory log sink for consoles and tests. |
| `Render/GpuTimer.hpp` | Asynchronous GPU timing of a frame or pass. |
| `Assets/HotReload.hpp` | `AssetManager::Reload` in place plus a polling `HotReloader`, `WatchShader`, `WatchScene`. |
| `DevUI/DevTools.hpp` | Optional Dear ImGui overlay (`-DENGINE_BUILD_DEVUI=ON`, not installed). See [developer tools](devtools.md). |

## Content

| Header | Purpose |
| --- | --- |
| `Assets/AssetManager.hpp` | Asset root resolution (`ENGINE_ASSET_ROOT`, `<exe>/assets`, installed share dir, `./assets`), path sanitisation, typed generational handles, reference-counted cache, placeholders on failure. `SetTextureFilter(Nearest)` for pixel art. |
| `Assets/AssetTypes.hpp`, `JsonAsset.hpp` | Texture, model, audio, text, and JSON payloads. |
| `Audio/AudioSystem.hpp` | miniaudio-backed playback: one-shot/looping voices, streamed music, Master/Music/SFX buses, focus pause, null mixer for tests. |

## Scene and gameplay

| Header | Purpose |
| --- | --- |
| `Scene/Scene.hpp`, `Entity.hpp`, `Components.hpp`, `Identity.hpp`, `EventBus.hpp` | Sparse-set entities with `Transform2D`, `Sprite`, `TilemapRef`, `Camera`, `Tag`; persistent `Identity`/`EntityRef` IDs (`FindByIdentity`, `Resolve`, transactional `RemapIdentities`); ordered systems; typed events. |
| `Scene/SceneSerializer.hpp`, `SceneManager.hpp` | Versioned, canonical JSON scenes (v1 2D, v2 3D hierarchy, v3 persistent identities/references); transactional load/transition; v1/v2/v3 fixtures in `tests/contracts/migrations`. |
| `Physics2D/World.hpp` | Swept AABB collision, tile grids, one-way platforms, triggers with enter/exit events, ray/box/overlap queries, layers/masks, spatial hash. |
| `Gameplay/CharacterController.hpp` | Kinematic platformer controller: grounding, coyote time, jump buffer, variable jump, one-way drop-through, moving-platform carry, `Launch()` for bounces. |
| `Gameplay/CameraFollow.hpp` | Dead zone, frame-rate independent smoothing, level bounds, eased transitions. |
| `Gameplay/GameStateStack.hpp` | Title/play/pause style state stack with deferred push/pop/replace, overlays, and update blocking. |
| `Gameplay/SaveGame.hpp` | `SaveData` (typed fields), `SaveFile` (versioned, checksummed JSON; backup fallback), `WriteFileAtomic` (temp + fsync + backup + rename), `DefaultSaveDirectory`, `CheckpointTracker`. |
| `Animation/SpriteAnimation.hpp` | Frame clips, `SpriteAnimator`, and a parameter/trigger-driven `AnimationStateMachine`. |
| `UI/Canvas.hpp`, `UIRenderer.hpp` | Retained panels, labels, buttons, progress bars; spatial keyboard/gamepad focus navigation and pointer input; drawing through `SpriteBatch`. |

## Testing your game

- Link `src/Engine/Tests/FakePlatform.cpp` (as `PlatformerPlaythrough` and
  `Scene3DPlaythrough` do) to run a real `Application` against a deterministic
  GLFW double and inject key, mouse and gamepad events. Keep the game in a
  library with a `render = false` option so the same code runs headless.
- Record the `ActionFrame` consumed each tick with `ActionRecording`; replaying
  it reproduces the simulation regardless of frame rate.
- Use the counters (`RenderDevice::GetLiveResourceCount`,
  `AssetManager::GetLiveAssetCount`, `AudioSystem::GetLiveVoiceCount`,
  `Memory::GetLiveBackingCount`) to assert nothing leaks at shutdown.

Design decisions: [ADR 0001 entity model](adr/0001-entity-model.md),
[ADR 0002 2D physics](adr/0002-physics2d.md), [ADR 0003 audio](adr/0003-audio.md),
[ADR 0004 3D rendering](adr/0004-render3d.md),
[ADR 0005 3D physics and animation](adr/0005-physics-animation3d.md),
[ADR 0006 gameplay framework](adr/0006-gameplay-framework.md),
[ADR 0007 developer tools and the 3D slice](adr/0007-developer-tools.md).

## Jobs, scripting and large worlds

| Header | Purpose |
| --- | --- |
| `Jobs/JobSystem.hpp` | Bounded FIFO CPU pool; thread-safe submit/statistics, future errors, drain/join shutdown. Jobs cannot wait on their own pool. |
| `Assets/AsyncAssetLoader.hpp` | CPU decoding on workers; owner-thread bounded cache/GPU publication, cancellation, explicit ready-reference transfer. Cached requests are immediately ready. |
| `Assets/PackedArchive.hpp` | Root-confined offline cooking, deterministic versioned archive, bounded independent reads/checksums. |
| `Scripting/LuaRuntime.hpp` | Protected, capped Lua gameplay VM with scene/input/audio/physics/root-confined read bindings and staged hot reload. |
| `World/Terrain.hpp` | Heightfields, render LOD mesh/error construction, screen-error LOD and distance HLOD hysteresis. |
| `World/WorldStreaming.hpp` | Bounded cell streaming volumes, reservations, owner backend publication, telemetry and double-origin rebasing. |

See [usage and limitations](jobs-scripting-streaming.md),
[ADR 0008](adr/0008-jobs-and-world-streaming.md) and
[ADR 0009](adr/0009-lua-gameplay-extension.md). `StreamingFlythrough` is the
real-GL reference backend; `AssetCooker --terrain-grid` generates its own-authored
content. Cooked cell format v2 (P25) adds typed props (`World::CellProp`) and
per-sample surfaces.

## Vehicles, navigation, AI and advanced rendering (P23–P25)

| Header | Purpose |
| --- | --- |
| `Physics3D/World.hpp` | `AddVehicle`/`SetVehicleInput`/`GetVehicleState`: Jolt wheeled vehicles (axles, suspension, differentials, anti-roll bars); the ID is the chassis body. |
| `Navigation/NavMesh.hpp` | Recast tile builds (any thread) and Detour path/nearest/raycast/random-point queries with area costs; tiles align with streaming cells. |
| `Navigation/TileStreamer.hpp` | Builds tiles on `Jobs` workers, publishes under a budget, cancels/removes with cell residency; cancelled builds count against `maxPending` until they finish, and refused requests are retried by the caller. |
| `Navigation/Crowd.hpp` | DetourCrowd agents with near/far/frozen level of detail. |
| `AI/BehaviorTree.hpp` | Shared immutable behaviour trees (reactive/memory composites, parallel, decorators) with per-agent instances and blackboards. |
| `AI/Traffic.hpp` | Lane-graph traffic: IDM car following, exclusive junction admission, obstacles, rate LOD. |
| `Animation/IK.hpp` | Two-bone IK and smoothed foot placement. |
| `Render3D/LightClusters.hpp` | CPU clustered-light binning used by the renderer (testable on its own); rejects invalid cameras (`Camera3D.hpp` `ValidateCamera`, also applied by `Renderer3D::Render`). |
| `Render3D/OcclusionCulling.hpp` | Conservative CPU occlusion buffer. |
| `Render3D/Atmosphere.hpp` | Time of day, sky radiance, weather and their mapping onto lights/settings. |
| `Audio/AcousticOcclusion.hpp` | Physics-ray occlusion for `AudioSystem::SetOcclusion`; reverb zones are on `AudioSystem`. |

See [the P23–P25 guide](sandbox.md), [ADR 0010](adr/0010-vehicles-navigation-ai.md)
and [ADR 0011](adr/0011-advanced-rendering-and-audio.md). `samples/OpenWorld` is the
sandbox prototype that uses all of them.
