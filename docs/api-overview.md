# API overview (2D foundation)

This page maps the public headers under `include/Engine/` to what they are for
and the rules they share. Every header starts with a contract comment (ownership,
threading, error behaviour); read that comment before using a class. For a
guided introduction see the [tutorial](tutorial-platformer.md); for a complete
game see `samples/Platformer2D`.

## Shared rules

- **Threading:** everything is main-thread only unless a header says otherwise.
  Only the audio mixer runs on its own (library-owned) thread.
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
- **Determinism:** fixed-step simulation code is built with
  `-ffp-contract=off` (GCC/Clang) so recordings replay identically across
  compilers and targets.
- **Versions:** while in `0.x`, breaking changes are listed with migration
  notes in [CHANGELOG](../CHANGELOG.md).

## Application and platform

| Header | Purpose |
| --- | --- |
| `Core/Application.hpp` | Owns the window, input, and memory service; runs `Initialize` → frame loop → `Shutdown`. Hooks per frame: `ProcessInput(dt)` (after input polling, before fixed steps), `FixedUpdate(fixedDt)` (60 Hz accumulator), `Update(dt)`, `Render()`; `OnWindowEvent()` for resize/focus/close. |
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
| `Render2D/SpriteBatch.hpp`, `TextureAtlas.hpp` | Sorted, batched sprites (layer, blend, texture). Nearest-filtered textures get a 1/64-texel UV inset so atlas neighbours never bleed. |
| `Render2D/Tilemap.hpp`, `TiledMap.hpp` | Chunked static tilemaps; Tiled JSON import (orthogonal, embedded tileset, tile and object layers). |
| `Render2D/TextRenderer.hpp`, `DebugDraw.hpp` | Built-in 8x8 bitmap font; lines, rectangles, and text for debugging and simple UI. |
| `Render2D/ParticleEmitter.hpp` | Fixed-capacity, seeded (deterministic) CPU particles drawn through `SpriteBatch`. |

## Content

| Header | Purpose |
| --- | --- |
| `Assets/AssetManager.hpp` | Asset root resolution (`ENGINE_ASSET_ROOT`, `./assets`, `<exe>/assets`, installed share dir), path sanitisation, typed generational handles, reference-counted cache, placeholders on failure. `SetTextureFilter(Nearest)` for pixel art. |
| `Assets/AssetTypes.hpp`, `JsonAsset.hpp` | Texture, audio, text, and JSON payloads. |
| `Audio/AudioSystem.hpp` | miniaudio-backed playback: one-shot/looping voices, streamed music, Master/Music/SFX buses, focus pause, null mixer for tests. |

## Scene and gameplay

| Header | Purpose |
| --- | --- |
| `Scene/Scene.hpp`, `Entity.hpp`, `Components.hpp`, `EventBus.hpp` | Sparse-set entities with `Transform2D`, `Sprite`, `TilemapRef`, `Camera`, `Tag`; ordered systems; typed events. |
| `Scene/SceneSerializer.hpp`, `SceneManager.hpp` | Versioned, canonical JSON scenes; transactional load/transition. |
| `Physics2D/World.hpp` | Swept AABB collision, tile grids, one-way platforms, triggers with enter/exit events, ray/box/overlap queries, layers/masks, spatial hash. |
| `Gameplay/CharacterController.hpp` | Kinematic platformer controller: grounding, coyote time, jump buffer, variable jump, one-way drop-through, moving-platform carry, `Launch()` for bounces. |
| `Gameplay/CameraFollow.hpp` | Dead zone, frame-rate independent smoothing, level bounds, eased transitions. |
| `Gameplay/GameStateStack.hpp` | Title/play/pause style state stack with deferred push/pop/replace, overlays, and update blocking. |
| `Gameplay/SaveGame.hpp` | `SaveData` (typed fields), `SaveFile` (versioned, checksummed JSON; backup fallback), `WriteFileAtomic` (temp + fsync + backup + rename), `DefaultSaveDirectory`, `CheckpointTracker`. |
| `Animation/SpriteAnimation.hpp` | Frame clips, `SpriteAnimator`, and a parameter/trigger-driven `AnimationStateMachine`. |
| `UI/Canvas.hpp`, `UIRenderer.hpp` | Retained panels, labels, buttons, progress bars; spatial keyboard/gamepad focus navigation and pointer input; drawing through `SpriteBatch`. |

## Testing your game

- Link `src/Engine/Tests/FakePlatform.cpp` (as `PlatformerPlaythrough` does) to
  run a real `Application` against a deterministic GLFW double and inject key
  and gamepad events.
- Record the `ActionFrame` consumed each tick with `ActionRecording`; replaying
  it reproduces the simulation regardless of frame rate.
- Use the counters (`RenderDevice::GetLiveResourceCount`,
  `AssetManager::GetLiveAssetCount`, `AudioSystem::GetLiveVoiceCount`,
  `Memory::GetLiveBackingCount`) to assert nothing leaks at shutdown.

Design decisions: [ADR 0001 entity model](adr/0001-entity-model.md),
[ADR 0002 2D physics](adr/0002-physics2d.md), [ADR 0003 audio](adr/0003-audio.md),
[ADR 0006 gameplay framework](adr/0006-gameplay-framework.md).
