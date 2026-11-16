# Physics2D and audio

Include `Engine/Physics2D/World.hpp`,
`Engine/Gameplay/CharacterController.hpp`, and `Engine/Audio/AudioSystem.hpp`.
These additions require no data migrations. Integration fix: Application no
longer calls raw glViewport before Render, because it invalidated RenderDevice's
cached camera viewport each frame. Render hooks must set their viewport through
RenderDevice or SpriteBatch (both shipped samples do this).

## Collision and movement

Units are arbitrary; Y points down. Use a fixed 60 Hz tick. The default
controller uses 180 units/s horizontal speed, 1,200 units/s² gravity, 380 units/s
jump speed, 600 units/s terminal fall speed, 100 ms coyote time and 120 ms jump
buffer. `CharacterTuning` exposes these and the jump release multiplier.

```cpp
Engine::Physics2D::World world;
auto floor = world.Add({{0, 100, 640, 20}});
auto player = world.Add({{20, 70, 18, 30}});
Engine::Gameplay::CharacterController character(player);
// In Application::FixedUpdate(dt):
world.BeginStep();
character.Step(world, {1.0f, false, false, false}, 1.0f / 60.0f);
world.EndStep();
```

The caller owns the world and IDs. IDs are local to their world and never reused
within that world's lifetime. `Get` returns null for stale IDs; `Move` rejects
them. Pointers from `Get` survive additions but not removal/world destruction.
All methods run on the simulation thread. Overlap uses strict area intersection;
touching edges are contacts only when swept into. Casts return the first solid
hit (fraction in [0,1]), or body=0/fraction=1; triggers are excluded from casts
and included in overlaps. Ray origins inside a solid return fraction=0.
Layers and masks must match in both directions. Equal-time hits prefer lower
body IDs. Tile-grid import expands each nonzero tile into an AABB.

Supported sweep domain: finite coordinates within ±1,000,000; positive
representable collider dimensions; each displacement component ≤10,000 units
per tick (600,000 units/s at 60 Hz). The thin-wall regression uses a 0.01-unit
wall near the origin at that maximum speed. Float spacing increases with world
coordinates: keep geometry dimensions above local float precision. Queries
covering over one million hash cells throw `length_error`. Invalid values throw
`invalid_argument`; initial solid overlaps throw `logic_error`. Construct levels
without penetration. Sweeps stop and slide, with exact contact-coordinate snaps.
This is a kinematic world: callers explicitly move bodies, with no implicit
integration, impulses, stacked rigid bodies or gravity outside the controller.

Call `BeginStep`, move platforms, step controllers, then `EndStep`. For a
platform with a rider, pass that rider as `Move(platform, delta, false, rider)`
so its starting contact does not block upward travel. The controller sweeps its
carry displacement while ignoring that support. Leave clearance around moving
platforms; multiple-rider pushing/crushing is a future gameplay policy (ADR 0002).
One-way platforms block downward top-face crossings from above. Down input
ignores one-way surfaces for 200 ms, never other solids.

Trigger enter/exit events are buffered until `EndStep`, sorted by ID within
enter/exit groups, with no user callback inside collision iteration. Fast
pass-through generates enter then exit in the same tick. Removing an overlapped
collider generates exit at the next `EndStep`; event IDs may therefore be stale.
Debug visualization uses `world.Draw(debugDraw, spriteBatch)` within Begin/End.
Slopes and Box2D rigid bodies are deliberately deferred by ADR 0002.

## Audio ownership and threading

```cpp
Engine::Assets::AssetManager assets(nullptr, "tests/assets/audio");
auto tone = assets.Load<Engine::Assets::AudioAsset>("tone.wav");
Engine::Audio::AudioSystem audio(true); // false for the system device
const auto voice = audio.Play(*assets.Get(tone), Engine::Audio::Bus::Music, true);
audio.SetVolume(Engine::Audio::Bus::Music, 0.5f);
auto stereo = audio.Mix(480); // null device only: 10 ms, interleaved float stereo
```

WAV, OGG/Vorbis and MP3 load through path-validated typed asset handles. Invalid
files yield a placeholder with an error; `Play` returns zero for placeholders,
decode/init failures, or the 256-voice limit. Asset metadata reports the mixer
output format (stereo, 48 kHz). Per-voice IDs are never reused in one AudioSystem.
Active voices retain shared compressed bytes after asset release/unload. PCM is
decoded incrementally, including music; compressed source is resident and bounded
by the asset system's 64 MiB limit. See ADR 0003 for the disk-streaming tradeoff.

Call control methods from one thread. The real device mixes internally; in null
mode one dedicated test thread may call `Mix` concurrently with control methods.
Join that thread before `Shutdown` or destruction. `Mix` permits up to 480,000
frames per call and throws on device mode/mix errors. Other invalid controls
(nonfinite/out-of-range volume or bus) throw `invalid_argument`.
No user callbacks run on the audio thread. `Stop` destroys a voice; `Pause`
preserves its cursor. `CollectFinished` reclaims one-shots (also called by Play).
Master/music/SFX volumes are independent in [0,1]. Focus loss stops the master
bus without clearing individual pause state; focus gain resumes the bus. Forward
`FocusLost`/`FocusGained` from `OnWindowEvent` to `SetFocused`. Allow one cached
480-frame mixing block for control changes, plus backend/device latency.

Shutdown is idempotent and destroys playing voices, decoders and buses before
the engine/device. All lifecycle control must finish before destruction.
`GetLiveVoiceCount` and `GetLiveAssetCount` expose shutdown baselines.

## Sample and checks

Build `PhysicsAudio2D`, then run from the repository root. Arrows move, Space
jumps, Down drops through platforms, Escape exits. Default uses the system audio
device and plays a quiet generated tone on jumps. `--null-audio` selects the CI
mixer; `--frames 180 --capture /tmp/physics-frames` runs scripted inputs and saves
frame readbacks. Physics debug outlines show tile seams, one-way and moving
platforms and a trigger. The sample forwards focus events to audio.

`ctest --test-dir build/debug -L physics2d --output-on-failure` runs regressions.
Use `-L audio` for decode, mixing, lifecycle, malformed corpus and concurrency.
Configure a separate build with `-DENGINE_ENABLE_TSAN=ON`; do not combine with
ASan. `ENGINE_BUILD_BENCHMARKS=ON` builds `Physics2DBench` (1,000 independently
moving kinematic boxes, 600 ticks), also recorded by Release CI. Baselines are
machine-specific, not a performance gate.

Manual per-OS audio acceptance: run the sample, verify jump tones, focus away
and back, verify pause/resume and absence of duplicate/stuck tones, then close
while playing. Record OS/device/backend, reviewer and date. Automated null
mixing does not certify physical output; see the phase evidence for open checks.
