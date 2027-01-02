# Changelog

All notable changes to this project are recorded here. The format follows
[Keep a Changelog](https://keepachangelog.com/en/1.1.0/). The project uses
semantic versioning from 1.0.0 onward; while in `0.x`, breaking changes are
allowed when they include a migration note and a changelog entry.

The first release tag will be `v0.1.0` only when the roadmap's M0 conditions
hold and the release gates in [`docs/release.md`](docs/release.md) pass. Nothing
in this file claims that a release has been published.

## [Unreleased]

- Added independent-source/build SDK and sample package parity checks, complete
  package file inventories, and isolated native Windows replay evidence. These
  are qualification tools, not a release or hardware sign-off.
- Add a standalone external-game template for installed Simulation or desktop SDKs,
  with asset copying, optional terrain cooking, ZIP packaging and relocation tests.

- Scene identity lookups honor in-place component edits. Identity lookup and
  child detachment during entity destruction require no allocations.

### Audit follow-up (2026-12-24)

- Packaging: Windows packages parse PE imports, bundle non-system DLLs such as
  `glfw3.dll` beside the executable before cooking, include the extracted
  `stb_vorbis` MIT notice, isolate `APPDATA`/`LOCALAPPDATA` during `--verify`,
  and offer `--verify-structure` for archive/layout/manifest/notice/dependency
  checks without launching the game. The hosted Windows job builds Release
  `Scene3D` and runs that structural verification.
- Windows paths: `GltfLoader` external buffers and texture URIs,
  `PackedArchive` entry names and the Scene3D/OpenWorld generated replay,
  save, screenshot, capture, CSV and archive paths keep UTF-8 filesystem
  paths instead of narrowing through the ANSI code page.
- Correctness: `Physics3D::World::SyncTransforms` validates all bindings and
  interpolated poses before writing any transform. `AssetManager::ResolveRoot`
  checks `ENGINE_ASSET_ROOT`, executable-adjacent/installed assets, then
  `./assets`, so a packaged game does not pick up an unrelated working-directory
  `assets/` directory.
- Scene format v3 (ENG-P2-003): `Identity`/`EntityRef` components and
  `SceneSerializer` v3 store persistent IDs and parent/reference links by ID,
  with transactional `Scene::RemapIdentities` for template instantiation.
  Versions 1 and 2 remain readable; v3 is written only when identity data is
  present and requires an ID on every entity. Migration fixtures cover save
  v1, scene v1/v2/v3 and input bindings v1.

- Sprite batches preserve layer, order, and submission order across textures
  and blend modes, so overlapping transparent sprites composite predictably.

### Windows build and tests (P01-T01)

- The MSVC Debug and Release builds compile with `/W4 /WX`, and the unit suite
  runs against the vcpkg GLFW DLL: the build drops GLFW's `dllimport`
  declarations so the tests' fake platform can replace its functions.
- Test data (`*.json`, `*.keys`, `*.rec`) is checked out with LF on every
  platform (`.gitattributes`). Existing Windows clones must check those files
  out again.
- Test executables report aborts and debug CRT errors on stderr instead of in a
  dialog that hangs unattended runs.
- Two allocation-failure tests are compiled out only where MSVC's checked
  iterators are on (Debug), because the standard library then allocates inside
  `noexcept` functions. MSVC Release, GCC and Clang still run them.
- Paths keep their Unicode names on Windows whatever the ANSI code page. Save,
  asset-root, bindings and replay diagnostics report paths in UTF-8 instead of
  throwing; `DefaultSaveDirectory` and `ENGINE_ASSET_ROOT` read the wide
  environment, so a non-ASCII user name no longer breaks saving; relative asset
  paths and Tiled tileset paths are decoded and joined as UTF-8. On Windows, a
  relative asset path that is not valid UTF-8 is now rejected instead of being
  decoded in the ANSI code page. Linux behavior is unchanged.

### Headless simulation (ENG-P2-002)

- Added the `GameEngine::Simulation` target and a desktop-free SDK build
  with `ENGINE_BUILD_DESKTOP=OFF`. The desktop application uses the same
  fixed-step scheduler, and action snapshots and latches can be used headlessly.
- Simulation-only package configuration now rejects unqualified or required
  desktop Engine lookups at configure. Use `COMPONENTS Simulation` for headless
  code. A relocated installed SDK contract checks actual import paths, builds
  independent consumers, and runs on Ubuntu/Windows without desktop discovery
  for the Simulation component.

### Stabilization milestone (ENG-P0/P1, Gate A candidate)

Implements Phase 0–1 of
[`.agents/ENGINE_PRODUCTION_READINESS_AUDIT_AND_ROADMAP.md`](.agents/ENGINE_PRODUCTION_READINESS_AUDIT_AND_ROADMAP.md)
plus the asset-generation (ENG-P2-001) and GL-state (ENG-P3-001) work that
milestone requires. Every audit probe (F01–F07, F06b) now reports the fixed
value and is covered by a regression test.

#### Fixed

- Saves (F01): a corrupt primary is never copied over the last good backup;
  backups rotate only validated generations through a synced staging file;
  newer-version primaries are refused; sync errors are reported; the temp file
  is read back and verified. A 240-case fault matrix always leaves a readable
  generation.
- JSON (F03/F08): documents are a typed tree with exact container sizes;
  duplicate keys, trailing content, out-of-range numbers, and input beyond the
  depth (128), node (524,288) or decoded-byte (64 MiB) limits are rejected.
- Scenes (F03): `SceneSerializer::Load` decodes into staged storage and
  commits only on success; empty entities round-trip; malformed shapes leave
  the scene, its systems and handlers untouched.
- Entities (F02): handles carry a per-scene, per-`Clear()` world id; foreign
  and cleared handles are rejected; wrapped generations retire their slot;
  allocation failures never publish partial state.
- Dispatch (F04): systems added or cleared during dispatch apply next tick;
  re-entrant dispatch throws; event handlers keep identity (mutable state
  persists), may unsubscribe themselves or others, and nested publishes are
  bounded.
- Physics2D (F05): contact snaps round outward, so fractional landings never
  report initial penetration; one-way colliders block only top-face entries
  (corner ties land).
- Animation (F06): state machine copies and moves own their clips with the
  cursor preserved; large steps keep the loop phase; the loop counter
  saturates.
- Assets (F06b): generations survive `Shutdown`, handles are owner-checked,
  wrapped slots retire, and cached loads never read or decode again.
- Camera2D (F07): world/screen mapping includes zoom, the truncated viewport
  size and the true top edge (≤0.5 px from the projection).
- Content (F08): Tiled maps, binding files and file reads are validated and
  bounded before use (single embedded tileset, GID range and flip flags,
  exact data sizes, kind-checked bindings, 64 MiB/8 MiB read caps).
- Context ownership (F10): the window, GL context and memory service are
  released after the derived application's members; no GL call is made
  without a live context; one window per process.
- GL state (F10): uploads no longer touch VAO state; stale vertex attributes
  are disabled; bindings are restored; failed creates keep the previous object.
- Timing and input (F11/F12): due steps are computed without drift at exact
  boundaries; input edges delivered during paused/minimized waits reach one
  tick; rates and catch-up are bounded; dropped time is reported.
- Lumen Leap (F11): focus pauses are recorded and replay identically; a
  buffered or same-tick tap jumps lower than a hold; continuing a later level
  keeps the full coin denominator.
- Packaging (F17): Lumen Leap archives are byte-reproducible (fixed metadata,
  sorted members) and carry a per-file `MANIFEST.sha256` that `--verify` checks.
- Builds (F09, #18, F15): the static C++ runtime is an explicit, probed
  packaging option, so clean Fedora builds no longer need `libstdc++-static`;
  the MSVC and AppleClang `-Werror` builds that failed on `main` are fixed.

#### Added

- `Assets::CheckedReader` and `CheckedMultiply` (`Engine/Assets/CheckedValue.hpp`).
- `JsonAsset::GetKind/IsArray/IsObject/GetObjectSize/GetKeys/EscapeKey` and
  `Parse` limits; `AssetManager::GetSourceReadCount/GetOwnerId`;
  `RenderDevice::GetOrphanedReleaseCount/GetEnabledAttributeMask`;
  `Application::GetFrameTiming` and `FrameTiming`; `Scene::GetWorldId`,
  `GetSystemCount`; `EventBus::GetSubscriptionCount`.
- `ENGINE_STATIC_CXX_RUNTIME` option and `package` preset;
  `package_platformer.py --runtime`.
- `scripts/ci_summary.py` CI gate; Fedora 43 container job; optional
  designated-GPU job; `docs/integration.md` stack manifest.
- `scripts/ci_local.py` and `scripts/ci_local.Containerfile`: run the
  workflow's jobs locally under GitHub's step rules (`--self-test` checks
  them); the CI gate of record while hosted runners are unavailable.
- ADR 0012: supported platforms, reference machines, CI capacity and save
  compatibility.

#### Changed (migration notes)

- `Scene::Entity` (12 bytes, adds `world`) and `AssetHandle` (adds the owner
  id) changed layout: rebuild every static consumer.
- `Application::Run` no longer destroys the window or shuts the memory service
  down; the destructor does, after the derived class's members. Code that
  expected the window gone right after `Run()` must destroy the application.
- A second live `Window` is rejected.
- `SceneSerializer::Load` keeps systems and event subscriptions on success and
  leaves the scene untouched on failure (it used to clear it). Unknown keys
  and wrong kinds are now errors.
- `TiledLoader::Load` leaves `out` unchanged on failure and rejects maps
  outside the documented subset; `ActionMap::LoadBindings` rejects malformed
  shapes it used to read as empty lists.
- `Config` rates must be in [1, 10000] Hz and `maxCatchUpSteps` in [1, 1000].
- Buffer/texture/shader/framebuffer `Create` keeps the previous object when it
  fails (it used to destroy it first).
- macOS is unsupported for now (ADR 0012): the AppleClang CI job is removed
  and no macOS package is produced. Supported platforms are Linux and Windows.
- `Platformer2D` links the system C++ runtime unless built with the `package`
  preset. Lumen Leap recordings carry `meta simulation 2`; `demo.rec`'s hash is
  `97471a34fb57eaac`.

### Added

- P23: Jolt wheeled vehicles behind `Physics3D::World` (axles, suspension,
  differentials, anti-roll bars, swept chassis, interpolated wheels) with
  regression scenes; Recast/Detour v1.6.0 (zlib, pinned archive) navigation
  tiles aligned with streaming cells, job-built `NavTileStreamer`, area costs,
  partial paths to unloaded tiles; `Navigation::Crowd` near/far/frozen LOD;
  behaviour trees (ADR 0010); IDM lane traffic with exclusive junctions,
  obstacles and LOD; two-bone IK and foot placement; a 13-joint walker rig.
- P24: CPU-clustered forward lighting (1024 point/256 spot lights), depth/normal
  prepass, half-resolution SSAO, SSR, two box-projected reflection probes,
  half-resolution volumetric fog with shadowed in-scattering, time of day/sky
  radiance/weather, wet surfaces and rain, conservative CPU occlusion culling,
  per-pass GPU timestamps, `RenderFeatureBench`; SFX reverb zones, per-voice
  occlusion filtering and physics-ray occlusion (ADR 0011: stay on GL 3.3).
- P25: `samples/OpenWorld` sandbox (4.1 km streamed world, town, car, on-foot
  character, traffic, pedestrians, day/night, weather), headless traversal/
  determinism/soak tests, packaging and a CI job; cooked cell format v2 with
  typed props and surfaces; `Instance::castShadows`.

- P20: bounded pooled jobs, future errors and draining shutdown; asynchronous text,
  JSON, image, audio and glTF/model decode, owner-thread cache/GPU commits,
  cancellation, count/byte/time admission, memory reservations and telemetry.
- P21 (owner-approved): private Lua 5.5.1 VM, MIT, compiled as C++ for binding
  unwinding; capped text-only scripts, scene/input/audio/physics/read bindings,
  contained errors and staged hot reload. No OS/file-write/package/debug access.
  Audio caps also validate cached payloads after host-side file replacement.
- P22: deterministic packed archives and `AssetCooker`, world-cell volumes and
  load/unload hysteresis, bounded decode/publication, terrain error-based LOD,
  static-prop HLOD, full-resolution Jolt heightfield collision, double global
  coordinates and rebasing. `OpenWorld` exercises the actual renderer/backend.
- Jobs/async stress, Lua binding/malicious corpus, archive/cell malformed corpus,
  streaming lifecycle/policy/image/fly-through tests, real-hour soak CLI and CI
  dispatch job; whole-suite TSan CI including optional developer tools.
- `scripts/local_sandbox_gate.py`: local Windows/Linux entry point for the
  P23-P25 streaming/AI/OpenWorld tests with optional OpenWorld budget smoke.

### Fixed

- P25: `WorldStreamer` no longer permanently blacklists a cell after a
  transient failure. Backend upload and archive I/O exceptions are retried
  after a per-cell exponential backoff (100 ms, doubling, capped at 30 s);
  malformed or over-budget cooked content and archive entry validation
  failures (missing entry, entry over the 64 KiB read budget, checksum
  mismatch) stay quarantined, since an immutable archive cannot repair them.
  `StreamingTelemetry` adds `quarantinedCells` and keeps `failedCells` as an
  alias of it.
- P25: `WorldStreamer` no longer starves when its wall-clock budget is spent on
  entry (one request, one ready upload and an urgent rebase still happen; the
  overrun is counted). DetourCrowd's proximity-grid hash no longer overflows
  signed int (marked compat copy). Jolt worlds above ~8k bodies no longer abort.
- P23: `NavTileStreamer` cancellation (replace/remove) no longer bypasses
  `maxPending`: cancelled builds stay counted until their jobs finish, drop
  their geometry immediately and skip Recast work if not started; the
  OpenWorld sandbox retries rejected tile requests (audit AUD-01).
- P24: an invalid camera (non-finite values, FOV outside (0, π), degenerate
  view/up, bad aspect or near/far) no longer reaches undefined float-to-int
  conversions in light clustering; cluster and occlusion indices clamp in
  float before converting (audit AUD-03).
- P25: the sandbox's 2 ms/128 MiB budget checks cover all main-thread
  streaming work per rendered frame (world updates, navigation publication and
  retries) and all streamed payloads (cells, navigation tiles, retained
  navigation inputs, per-build reservations), not only `WorldStreamer::Update`
  (audit AUD-02). Soak laps report in-process RSS and peak RSS.
- P25: creating a `Mesh` or untextured `Model` no longer forces a glthread
  round trip (full state save, extension enumeration, `glGetError`). Under
  Mesa's default threaded dispatch those waits stretched streamed cell uploads
  past 2 ms with under 1 ms of CPU. Such upload errors are reported by the next `Render`. OpenWorld
  also defaults to `mesa_glthread=false` on Linux (environment overrides it):
  with glthread a strict lap failed on 2.09 ms of streaming CPU in a frame with
  two cell uploads (batch copies on the main thread). Its budget check
  fails on streaming CPU time or blocking above 2 ms per frame and reports,
  without failing, wall-clock overruns caused only by OS preemption.
- P20/P25: `Jobs::JobSystem` workers run as `SCHED_BATCH` on Linux, so a worker
  woken by `Submit` no longer preempts the submitting thread. In OpenWorld,
  navigation submissions had taken 1.5–1.7 ms of wall time for 0.3–0.5 ms of
  CPU.
- P25: OpenWorld `--perf-csv` rows now match the header. Earlier rows had no
  `stream_world_ms`/`stream_nav_ms` values, so later columns were shifted. A
  `stream_cpu_ms` column (streaming thread-CPU time) is added. On glibc, the lap
  and `memory` lines also report heap in-use and reserved bytes.

### Changed

- P25: the P22 fly-through binary is now `StreamingFlythrough`; `OpenWorld`
  names the sandbox. Physics3D uses Jolt's malloc-fallback temp allocator.
  `TrafficSystem::AddObstacle` gains an optional `stopsCarsInJunctions` flag.
- P23–P24: `Renderer3D::Render`, `BuildLightClusters` and
  `LightClusters::ClusterOf` throw `std::invalid_argument` for cameras that
  `Render3D::ValidateCamera` rejects. `NavTileStreamer::Request` also returns
  false while cancelled builds still occupy the in-flight bound (callers retry);
  `TileStreamTelemetry` adds `retired`, `inputBytes` and `skipped`.
- P24: `Renderer3D::Render` accepts more lights when `clusteredLighting` is on
  (default); the uniform 8-point/4-spot path remains for `clusteredLighting =
  false`. The default sky convolution is shared with reflection probes.

- Logger level/sink publication is thread-safe; sink calls serialize and preserve
  mutable callback state. Global frame memory and cache remain main-thread only;
  private worker-owned allocators have atomic diagnostic backing counts.
- Cached loads avoid decoding/uploading twice; cache generations survive shutdown
  and reuse. JSON rejects excessive depth, nodes and decoded payloads explicitly.
  Image orientation is thread-local for independent parallel decoders.
- Jolt 5.6 keeps its solver/pin with the upstream 5.7 job-completion publication
  fix backported through a hash-checked include overlay. Repeated paused body
  changes periodically maintain broadphase nodes, preventing long-streaming
  exhaustion. Both fixes have failing-before/passing-after regressions.

### Added (earlier phases)

- P18: `samples/Scene3D` is now "Lantern Yard", the 3D vertical slice: a
  third-person skinned character (idle/walk/run state machine) in a lit,
  shadowed courtyard with Jolt physics props, a kinematic gate opened by a
  pressure-plate overlap trigger, lantern triggers with point lights and spatial
  audio, a camera that turns (Q/E, right stick) and avoids walls, title/pause/
  victory menus and HUD, and checksummed checkpoint saves. The level is scene
  JSON (`Tag` + `Transform3D`). Bundled autopilot recording (`--demo`),
  `--perf-csv` with GPU time/draw calls/triangles, screenshots, video and
  resource checks. Game logic lives in the `Scene3DCore` library.
- P18: `Scene3DPlaythrough` (key-script and replay playthroughs at
  30/60/144/1000 FPS, continue-from-save, pause-menu save and quit, soak),
  `scene3d-replay-graphics`, `tutorial-3d-smoke`; `docs/tutorial-3d.md` with
  the compiled `samples/Tutorial3D` program (snippet-checked);
  `scripts/package_sample.py` packages and verifies either slice.
- P19: `Profiler` CPU scopes (`ENGINE_PROFILE_SCOPE`, Application loop
  instrumented), `Log::History` console sink, `Log::ToString`/`WriteDefault`,
  `Render::GpuTimer`, `AssetManager::Reload`/`GetSourceFile`, `HotReloader`,
  `WatchShader`, `WatchScene`.
- P19: optional `GameEngine::DevUI` target (`ENGINE_BUILD_DEVUI`, default OFF,
  `devui` presets; Dear ImGui v1.91.9b pinned by commit and SHA-256): frame-time
  graph, CPU scopes, GPU timers, draw calls, memory budgets, log console, scene
  inspector with edit and save, hot-reload panel, collider/pause/step toggles.
  Not installed; `scripts/check_no_imgui.py` verifies shipping artefacts.
  Samples wire it through `samples/common/DevToolsHost.hpp` (F1, `--devui`).
- P19 tests: profiler/log/hot-reload unit tests, `hot-reload-graphics`,
  GPU timer render test, `devui-headless`, `devui-render`,
  `devui-scene3d-inspector`. ADR 0007.
- P16: pinned Jolt 5.6.0 behind Physics3D; rigid shapes/bodies, collision layers,
  constraints, CCD, queries, virtual capsule characters, fixed-step scene sync,
  interpolation and collider debug lines. Spatial miniaudio voices/listener.
- P17: glTF skeleton/skin/TRS clip import; GL 3.3 instanced GPU palettes and
  animated culling/shadows; sampling, crossfades, 1D/2D blend spaces, parameter
  state machine, buffered events and optional translational root motion.
- PhysicsAnimation3D sample, own-authored humanoid/corpus, known-pose and image
  tests, 100-character reference and 1000-body measurement harness.


- P14: private pinned cgltf importer with bounded root-relative reads; static
  glTF/GLB meshes, textures/materials, sparse accessors and node hierarchy.
- 3D math, perspective camera, GPU Mesh/Model, glTF metallic/roughness forward
  PBR, sRGB colour textures, mipmaps/anisotropy and HDR tone-mapped targets.
- Scene Transform3D/Hierarchy, cycle-safe parenting/world transforms and v2
  serialization; v1 2D fixtures/output remain supported.
- P15: three directional shadow cascades and four shadowable spots, receiver-plane
  PCF bias, skybox/diffuse/specular IBL, bloom, FXAA and colour grading.
- Frustum culling, static instancing, asynchronous GPU timestamp queries and
  frame statistics; all GL objects are included in live-resource counters.
- Scene3D sample, independent CPU PBR references, standard Khronos models,
  malformed-import corpus, GL state/visibility/alpha/shadow/post regressions,
  sanitizer CI coverage, ADR 0004 and docs/render3d.md.

- P12 gameplay framework: `ActionMap` (keyboard/mouse/gamepad bindings, dead
  zones, runtime rebinding, versioned JSON binding files), `ActionLatch`,
  `ActionRecording`, `InputNames`; `Animation::SpriteAnimator` and
  `AnimationStateMachine`; `Gameplay::GameStateStack`; `Gameplay::SaveFile`,
  `SaveData`, `WriteFileAtomic`, `DefaultSaveDirectory`, `CheckpointTracker`;
  `Gameplay::CameraFollow`; `UI::Canvas` and `UI::UIRenderer` with gamepad focus
  navigation; `Render2D::ParticleEmitter`; ADR 0006.
- `Application::ProcessInput(dt)` hook, called once per active frame after
  input events and before the frame's fixed steps.
- P13 vertical slice `samples/Platformer2D` ("Lumen Leap"): two Tiled-format
  levels, title/pause/controls/level-clear/victory states, checkpoints with
  save and continue, enemies, collectibles, music and effects, keyboard and
  gamepad; bundled demo recording; frame-time capture; video/screenshot capture.
- `PlatformerPlaythrough` test: recorded keyboard input through the fake
  platform completes both levels; replays at 30/60/144/1000 fps produce the
  same hash; continue-from-save; rebinding through menus; looping soak.
- `scripts/package_platformer.py` (package + verify), `samples/TutorialPlatformer`,
  `docs/getting-started.md`, `docs/api-overview.md`, `docs/tutorial-platformer.md`,
  and the `tutorial-snippets` check.
- `AssetManager::SetTextureFilter()` and `Texture2D::GetFilter()`;
  `CharacterController::Launch()`.

### Fixed

- Assets: `JsonAsset::GetArraySize` derives an array's length from the node kind
  recorded by the parser instead of counting flattened descendant keys. An array
  whose elements carry no scalar of their own (for example `[{}, {}]`) previously
  measured as zero, so `SceneSerializer::Load` reported success on a scene it
  could not populate. A missing or non-array `entities` is now rejected without
  modifying the caller's scene; a legitimately empty `entities` array still
  loads.
- Assets: added `JsonAsset::IsArray`, which distinguishes a present-but-empty
  array from a path that is not an array at all. `JsonAsset::Has` now asks the
  recorded node kinds, so empty objects and arrays are present and a wrong-typed
  `entities` object is diagnosed as not an array rather than missing.
- Physics2D: removing a body between `Move()` and `EndStep()` no longer
  publishes an enter event naming a body that no longer exists; `Remove()` now
  purges the id from pending trigger crossings.
- Build: the installed-header seam check names symbols that actually exist. It
  previously listed `InitForTesting` and `backingFailureCountdown`, neither of
  which is a symbol in this tree, so it passed without being able to detect a
  leak. It now fails when a listed symbol is absent from the source tree, or
  when the installed tree contains no headers.
- Physics2D: a body ending exactly on a trigger's edge no longer fires a
  trigger enter event; rays exactly on the seam between two colliders now hit.
- Render2D: nearest-filtered sprites and tiles no longer sample neighbouring
  atlas cells at their edges (1/64-texel UV inset; linear textures unchanged).
- ActionMap: a binding released and pressed again within one frame reports a
  new press.

### Changed

- Engine and sample simulation code build with `-ffp-contract=off` on
  GCC/Clang so recordings replay identically across compilers and targets.

- Application leaves viewport setup to the renderer, preserving letterboxing
  across frames instead of bypassing the RenderDevice cache.
- P10 swept AABB/tile collision world, spatial hash, filters, trigger events,
  ray/box/overlap queries, collider debug draw, and tuned kinematic controller
  with grounding, one-way/moving platforms, coyote time and buffered/variable jumps.
- P11 miniaudio WAV/OGG/MP3 assets, looping/one-shot playback, incremental
  compressed music, volume buses, focus pause, null mixer and TSan CI job.
- `PhysicsAudio2D` interactive sample, deterministic physics regressions,
  1,000-box benchmark, audio decode/mixing/concurrency/malformed-file tests.
- ADRs 0002/0003 and `docs/physics-audio.md` document contracts and limitations.

- MIT `LICENSE` for the engine, copyright (c) 2026 Novrus Shehaj.
- `THIRD_PARTY.md` with the hybrid system/vendored/pinned-`FetchContent`
  dependency policy, the current inventory, and release attribution rules.
- `CONTRIBUTING.md`: build/test/format workflow, branch and commit conventions,
  review policy, dependency rules, security reporting, and release process.
- `.github/PULL_REQUEST_TEMPLATE.md` aligned with the roadmap's phase checklist.
- `docs/security-scan.md` and the redacted full-history gitleaks report under
  `.agents/evidence/p02/`.
- `CHANGELOG.md` and a `docs/release.md` versioning/tagging scheme.
- CMake install rules for `LICENSE`, `THIRD_PARTY.md`, and `CHANGELOG.md`.
- `Engine::Core/Log`: level filtering, a pluggable sink, a default stderr sink,
  and a fatal path with a stack trace where supported.
- `ENGINE_ASSERT` (debug-only, not evaluated under `NDEBUG`) and
  `ENGINE_VERIFY` (always evaluated), both routed through the fatal handler.
- `MemoryConfig` sizes in `Application::Config::memory`, the per-frame linear
  scratch arena reset by the run loop, and `Memory::GetLiveBackingCount()`.
- Private test seams under `src/Engine/Testing/`, the assertion death test, and
  `cmake/CheckInstalledHeaders.cmake`.
- `GraphicsLifecycleTest`: 100 real Application/window/GL-context create and
  destroy cycles, labelled `graphics`, with a headless skip.
- `unit`/`graphics` CTest labels, release/CI test presets, Clang configure/build
  presets, and the `foundation-benchmark-csv` artifact upload.
- `FixedUpdate(fixedDt)` with a persistent accumulator, configurable
  `fixedUpdateRate`/`maxCatchUpSteps`, and `GetInterpolationAlpha()`.
- Minimized/paused `glfwWaitEventsTimeout` pacing and an optional frame limiter
  when vsync is off.
- Engine-owned `Platform/Window` with resize/framebuffer/focus/close/content-scale
  events, OpenGL context creation, forward-compatible core hints, and
  `GL_KHR_debug` logging.
- Engine input enums (`Key`, `MouseButton`, `GamepadButton`, `GamepadAxis`,
  `KeyAction`, `CursorMode`) across setters and queries, plus engine `Vec2`;
  integer overloads remain as one-release compatibility shims.
- `Application::OnWindowEvent()` receives queued resize, framebuffer-resize,
  focus, close, and content-scale events.
- Vendored glad 2.0.8 GL 3.3 core loader; GLFW/GL are no longer exposed by
  public headers.
- Windows (MSVC) and macOS (AppleClang) CI jobs running the unit label;
  generator-neutral base presets.
- `Engine::Render::RenderDevice` with move-only RAII `Shader`, `VertexBuffer`,
  `IndexBuffer`, `Texture2D`, and `Framebuffer` objects; vertex layouts, draw
  submission, blend/depth/scissor state, and draw/state/error/resource
  counters.
- GLSL compile/link diagnostics with source-line context and contained GL error
  reporting.
- `RenderTests`: llvmpipe-compatible offscreen triangle and textured-quad image
  tests with tolerance comparison, shader-error checks, and zero-live-resource
  verification.
- Sandbox now draws a textured quad and can write a PPM screenshot.
- `Engine::Assets::AssetManager` with development/packaged asset-root
  resolution, path sanitisation, typed generational handles, reference-counted
  caching, explicit unload/shutdown, and placeholder assets on failure.
- PNG/JPEG loading through vendored stb_image, text/shader-source loading, and
  JSON loading through vendored picojson with dotted scalar paths.
- Asset tests for handle reuse/staleness, double release, missing files, path
  traversal/symlink escape, malformed JSON, and a truncated/random image corpus;
  the graphics test loads a PNG/JPEG and renders the texture.
- `Render2D::SpriteBatch` with layer/texture/blend grouping, tint, flip,
  rotation, atlas regions, and draw-call counters.
- `Camera2D` virtual resolution with integer/fractional aspect-fit viewport,
  `TextureAtlas`, chunked static `TilemapRenderer`, built-in bitmap
  `TextRenderer`, and `DebugDraw`.
- Tiled JSON import for orthogonal maps with embedded tilesets, tile layers,
  object layers, and array tile data; sample map, tileset, and committed
  reference image under `tests/assets/`.
- `Render2DTests` covering batching/sorting, transforms, camera scaling, text,
  debug primitives, Tiled/tilemap reference comparison, and a 10k-sprite
  baseline.
- In-house sparse-set `Scene` with generational `Entity` handles, `Transform2D`,
  `Sprite`, `TilemapRef`, `Camera`, and `Tag` component pools, ordered
  fixed/update systems, and a typed gameplay `EventBus`.
- Versioned canonical JSON `SceneSerializer`, committed `scene-v1.json` fixture
  with byte-stable round-trip, and transactional `SceneManager` load/transition/
  unload.
- ADR 0001 choosing the in-house component store over EnTT for Gate A.
- Scene tests for handle staleness/reuse, iteration during destruction, system
  order, events, JSON round-trip, newer-version rejection, and transition
  baselines.


### Changed

- P18: the P15 renderer demo formerly named `Scene3D` is now
  `RenderShowcase3D` (same options); `Scene3D` is the vertical slice.
  `scripts/package_platformer.py` is an alias for
  `scripts/package_sample.py --sample platformer`; packages are stripped of
  debug info and verified to contain no ImGui code.
- P19: the fake test platform injects cursor, mouse-button and scroll events.

- Engine and sample simulation code build with `-ffp-contract=off` on
  GCC/Clang so recordings replay identically across compilers and targets.
- README licensing and dependency-policy text now records the MIT grant and the
  hybrid acquisition policy instead of the previous blocked/no-grant state.
- `docs/release.md` records the resolved licensing gate, the secret-scan status,
  and the versioning/tagging rules.
- CMake package compatibility changes from `SameMajorVersion` to
  `SameMinorVersion` while the project is in `0.x`, so a `0.1` consumer is not
  silently paired with a future `0.2` package.
- `scripts/source_archive.py` includes `LICENSE`, `CHANGELOG.md`,
  `CONTRIBUTING.md`, and `THIRD_PARTY.md`.
- Application, GLFW callback, and Memory diagnostics now route through
  `Core/Log`; the default sink is the only direct stderr writer in the engine.
- The run loop clears the linear allocator at the start of every frame, making
  it an explicit frame scratch arena.
- `FoundationBench` uses the public live-backing count instead of a private
  source-relative include.
- The deterministic suite grows to 85 cases; the assertion death path is a
  separate CTest registration.
- GLM was removed as a build dependency when `Mouse` moved to `Engine::Vec2`.
  The public API no longer includes GLFW, OpenGL, or GLM headers.
- CI is reorganized into GCC, Clang, format, and graphics jobs; the format gate
  uses the pinned clang-format 18.1.8 wheel.

### Fixed

- Phase 00 baseline: allocation probe new/delete family matching, clean-tree
  source-archive creation, unused `kTiny`, stale formatter/CI/sanitizer text,
  and the pre-P00 release-note commit statement.
- Phase 03 closed D6 (test seams removed from public headers), D7 (configurable
  memory and a real frame-arena consumer), and D10 (logging, assertions, and
  fatal diagnostics).
- Phase 04 closed D3 (idle busy-spin) and D11 (variable-step-only simulation)
  and completed TIME-001: fixed-step accumulator, catch-up cap, interpolation
  alpha, event waits while idle, and optional frame limiting.

### Removed

- Phase 00 removed the unreferenced header-self-containment helper, the unused
  validation script, the five comment-only test headers, and the duplicate
  `engine-tests-headless` CTest registration.

## CI activation status

The Phase 01 workflow/toolchain is merged, but hosted GitHub Actions execution
and branch protection were deferred by owner instruction. No hosted run is
claimed green; CI-001, TEST-001, PERF-001's CI-artifact criterion, and QUAL-001
remain open until a hosted matrix executes. This is a release blocker.
