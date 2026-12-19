# Changelog

All notable changes to this project are recorded here. The format follows
[Keep a Changelog](https://keepachangelog.com/en/1.1.0/). The project uses
semantic versioning from 1.0.0 onward; while in `0.x`, breaking changes are
allowed when they include a migration note and a changelog entry.

The first release tag will be `v0.1.0` only when the roadmap's M0 conditions
hold and the release gates in [`docs/release.md`](docs/release.md) pass. Nothing
in this file claims that a release has been published.

## [Unreleased]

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
