# Development and public contracts

## Build from a fresh clone

Everything below needs only a C++17 compiler, CMake 3.21+, a formatter, and installed GLFW 3.3+/OpenGL development packages. glad is vendored under `third_party/glad/`. No repository-local tool tree is required. Current platform dependencies are installed system-wide or supplied through `CMAKE_PREFIX_PATH`; future non-system dependencies follow [THIRD_PARTY.md](../THIRD_PARTY.md): vendored small libraries or `FetchContent` pinned to a full commit hash. Floating versions are not accepted.

Install the dependencies for your platform, then build. On Debian/Ubuntu:

```sh
sudo apt-get install -y libglfw3-dev libgl1-mesa-dev clang-format-18
```

On Fedora:

```sh
sudo dnf install -y glfw-devel mesa-libGL-devel clang-tools-extra
```

### Static C++ runtime (packaging only)

`ENGINE_STATIC_CXX_RUNTIME` (default `OFF`; `ON` in the `package` preset) links
`libstdc++`/`libgcc` statically into the sample games (`Platformer2D`, `Scene3D`,
`OpenWorld`) for relocatable Linux packages. It is supported only for Linux
GCC/Clang builds without sanitizers, and configure runs a test link first:
without the static archive it fails with the package to install (Fedora/RHEL:
`sudo dnf install libstdc++-static`; Debian/Ubuntu ship it with `g++`). Debug,
Release, sanitizer and consumer builds never need it (issue #18).
`scripts/package_sample.py --runtime build|static|system` (also accepted by the
`package_platformer.py` alias) states the linkage being packaged and verifies it
with `ldd`. On Windows the script bundles non-system imported DLLs (`glfw3.dll`)
beside the executable and checks them with a PE import parser; the package
README records that the MSVC runtime is a system prerequisite.
`--verify-structure` checks an archive's layout, manifest, licences/notices and
library resolution without launching the game; `--verify` also plays the
bundled demo (with `APPDATA`/`LOCALAPPDATA` directed to a temporary directory
on Windows).

From the repository root, using the presets (no extra flags when dependencies are installed system-wide):

```sh
cmake --preset debug
cmake --build --preset debug --parallel 2
ctest --test-dir build/debug --output-on-failure --no-tests=error
```

Substitute `release` or `sanitize` for `debug` to select the other configurations. If your dependencies live in a non-standard prefix, pass it once at configure time:

```sh
cmake --preset debug -DCMAKE_PREFIX_PATH="/opt/deps"
```

The manual equivalent, without presets, is:

```sh
cmake -S . -B build/debug -DCMAKE_BUILD_TYPE=Debug -DENGINE_WARNINGS_AS_ERRORS=ON
cmake --build build/debug --parallel 2
ctest --test-dir build/debug --output-on-failure --no-tests=error
```

The sanitizer configuration requires the GCC/Clang ASan and UBSan runtime libraries. Do not suppress sanitizer findings as a workaround.

### Formatting

The gate is pinned to clang-format 18 exactly. `python3 scripts/format.py --check`
fails closed (exit 2) when the requested binary is missing or is not version 18.
Install it with whichever method fits your host; all of these are supported:

```sh
# Debian/Ubuntu
sudo apt-get install -y clang-format-18

# pip wheel (use a virtual environment outside the repository if the system
# Python is externally managed)
python3 -m venv "$HOME/.venvs/clang-format-18"
"$HOME/.venvs/clang-format-18/bin/pip" install 'clang-format==18.*'
python3 scripts/format.py --check "$HOME/.venvs/clang-format-18/bin/clang-format"

# uv (installs clang-format on PATH)
uv tool install 'clang-format==18.1.8'
python3 scripts/format.py --check clang-format

# container, no host install
docker run --rm -v "$PWD:/src" -w /src python:3.12-slim \
  sh -c "pip install -q 'clang-format==18.*' && python3 scripts/format.py --check clang-format"
```

Use `python3 scripts/format.py <path-to-clang-format>` to apply the same policy.
The formatter only needs an executable path; the virtual environment lives
outside the repository.

Historical command-level evidence from the original completion session, including arguments, exit codes and logs, is in `.cursor/evidence/commands.json`. That session used a local `.tools/` tool tree on a different machine; it is retained as a record and is not required to build.

Submission, review, dependency, security, and release rules are in
[CONTRIBUTING.md](../CONTRIBUTING.md). Dependency acquisition and attribution
are in [THIRD_PARTY.md](../THIRD_PARTY.md); the secret-scan result is in
[security-scan.md](security-scan.md); version and tag rules are in
[release.md](release.md).

## Headless simulation SDK

`GameEngine::Simulation` provides the fixed-step scheduler used by
`Application`, plus `ActionFrame` and `ActionLatch` for input supplied by the
host. It requires only a C++17 toolchain. Configure a simulation-only build
with no desktop library discovery or third-party downloads:

```sh
cmake -S . -B build/headless -DENGINE_BUILD_DESKTOP=OFF
cmake --build build/headless
ctest --test-dir build/headless --output-on-failure --no-tests=error
cmake --install build/headless --prefix "$PWD/build/headless-sdk"
```

An installed consumer can use `find_package(GameEngine 0.1 REQUIRED COMPONENTS
Simulation)` and link `GameEngine::Simulation` from either SDK. See
[`tests/contracts/headless`](../tests/contracts/headless) for a consumer that runs
10,000 ticks at three frame cadences. The caller provides elapsed seconds to
`SimulationHost::BeginFrame`, consumes scheduled ticks with `ConsumeStep`,
and owns simulation state and output. The simulation-only build includes
only this SDK and its contract test when tests are enabled. The default build
still provides the full `GameEngine::Engine` target. Unqualified
`find_package(GameEngine 0.1 REQUIRED)` means the desktop SDK, so requesting it
from a Simulation-only installation now fails at configure with an explicit
message instead of reporting success with a missing target.

Use the same installed-SDK relocation contract as hosted CI:

```sh
python3 scripts/check_sdk_relocation.py --build-dir build/headless \
    --work /tmp/game-engine-sdk-contract --config Release
```

Pass a new work directory. The check installs then moves the prefix to a path
with spaces, copies consumer sources away from the repository, checks imported
binary/header locations are inside the relocated prefix, builds/tests Simulation
with desktop package lookup disabled, and requires default/explicit Engine
requests to reject a simulation-only SDK. For a full desktop install add
`--desktop` and use `--desktop-cmake-arg=-DCMAKE_TOOLCHAIN_FILE=...` if needed
for its development dependencies (e.g. vcpkg on native Windows). This tests
both components; desktop dependencies stay disabled for the Simulation consumer.
The same contract runs on standard Ubuntu and Windows hosted jobs; passing is
not graphical, controller or clean Windows packaged-game acceptance.

## Architecture

Engine owns one main-thread Application, its Window, InputSystem and Memory service. Copy/move ownership is forbidden. Callbacks detach before input/window destruction; the platform window's user pointer belongs to Window. Standalone InputSystem borrows a live Window and owns its callbacks exclusively. A second InputSystem or Application is rejected. Methods are not synchronized; calling from another thread violates the contract.

`Run`: Initialize → BeginFrame → poll → finalize input → FixedUpdate (0..maxCatchUpSteps) → Update → Render/swap → Shutdown. Close during poll skips hooks; Close during FixedUpdate stops before Update/Render. Render/swap require a context and positive framebuffer size; minimized frames skip Update too. Unfocused pause is optional. Elapsed paused or minimized time is discarded via the platform event wait, not accumulated as simulation time. Double clock samples produce nonnegative deltas capped at 0.25 seconds. Shutdown is invoked once only if Initialize completed; the first hook exception is rethrown after unconditional native cleanup. Derived RAII members must clean partially initialized user resources. `GetInputSystem` throws after Run; `GetWindow().IsValid()` becomes false, context availability is false, and `GetTime()` returns zero.

`FixedUpdate(fixedDt)` runs from a persistent accumulator at `Config::fixedUpdateRate` (default 60 Hz) with `Config::maxCatchUpSteps` (default 8). A frame's delta is added to the accumulator; at most the catch-up budget runs, and excess time is dropped rather than causing a spiral. All fixed steps in one frame see the same input snapshot. `Update(dt)` remains the variable-step per-frame hook; its signature is unchanged. `GetInterpolationAlpha()` returns the accumulator remainder divided by the fixed step in `[0, 1)` and is intended for rendering between simulation steps. With `vsync=false`, `Config::frameLimiter` can pace active frames to `Config::frameLimitRate`; the limiter is ignored when vsync is on. Invalid rates or zero catch-up steps are rejected at construction.

Keyboard/mouse held state includes the press frame; both edge flags can be true for a tap within one poll. BeginFrame expires edges. Repeat does not create new edges. Focus loss clears held/edge state and disables text. Mouse samples initial cursor and accumulates motion/scroll; cursor mode targets its borrowed owner. Invalid indices return released/zero/false as appropriate. Text is UTF-8, limited to 4096 bytes per frame, never splits a scalar, rejects surrogates and values above U+10FFFF, ignores disabled appends, and exposes overflow/invalid flags. BeginFrame/Clear reset text and flags. Allocation failure drops the whole scalar and sets overflow; it cannot escape the callback.

Gamepad slots retain their object identity until InputSystem destruction. GetGamepad(id) returns null for absent/invalid/failed devices; GetFirstGamepad chooses the lowest available ID. Retained borrows reset buttons/axes on disconnect/failed fetch and remain valid through reconnect. Unsupported joysticks are excluded. Names are refreshed on connection, not every frame.

Linear allocation supports power-of-two alignment by padding the actual backing address; it returns null if size plus padding cannot fit. Zero size returns null, zero capacity is valid. Pool construction requires positive object size, power-of-two alignment no greater than max_align_t, and at least one slot. Stride also aligns free-list pointers. Allocate() uses the configured contract; explicit Allocate(size, alignment) rejects zero/oversized/incompatible requests. Invalid/null/interior/foreign/double frees leave state unchanged. One byte of occupancy metadata per slot makes frees constant time. Neither allocator destroys caller objects. Destroy placement objects before Clear; Clear invalidates every borrow, resets usage and preserves peak. Memory Init is transactional, rejects repeated Init, and Shutdown is idempotent; service getters return null outside its lifetime.

`MemoryConfig` (`linearSize`, `poolSlotSize`, `poolSlotAlignment`, `poolSize`) is part of `Application::Config::memory`; defaults are 1 MiB, 64-byte slots, `max_align_t` alignment, and 64 KiB. The linear allocator is the per-frame scratch arena: the run loop clears it at the start of every frame, so allocations made during `Initialize` and previous frames are invalid before the first `Update`. Use the pool allocator or the heap for state that must outlive a frame. `Memory::ResetFrameArena()` exposes the same reset for tests; `Memory::GetLiveBackingCount()` is a diagnostic count of native backing allocations.

No engine factory is exposed: Sandbox constructs its local derived type directly. API compatibility breaks include optional gamepad pointer lookup, explicit BeginFrame, bounded UTF-8 text, stricter allocations, noncopyable ownership, one-shot Run, configurable memory sizes, and CMake 3.21 minimum. The test seams `Memory::InitForTesting` and `InputSystem::s_ActiveInputSystem` are no longer public; they were never supported application APIs.

## Platform and public API

`Engine::Window` owns the native window, OpenGL context, event queue, content
scale, and swap/poll/wait operations. `Application` owns a `Window`; the public
headers include no platform or graphics headers. `GetWindow()` returns the
engine window, not a native handle. The native handle is available only as an
opaque `void *` for the input implementation.

`InputCodes.hpp` defines `Key`, `MouseButton`, `GamepadButton`, `GamepadAxis`,
`KeyAction`, and `CursorMode`. `SetKeyState()` and `SetButtonState()` accept
these enums; the old integer overloads remain for one `0.x` release as
compatibility shims. `Mouse` returns engine `Vec2` values, so GLM is no longer
part of the public API or the build.

The vendored glad 2.0.8 loader is initialized by `Window` after context
creation. The window requests a 3.3 core context with forward compatibility,
enables a debug context when `Config::diagnostics` is set, and routes the
`GL_KHR_debug` callback through `Core/Log` when the driver exposes it.
`Window::TakeEvents()` returns resize, framebuffer-resize, focus, close, and
content-scale events. `Application` drains them each frame and delivers them
through `OnWindowEvent()`; focus loss has already reset input synchronously.
Code that owns a `Window` directly may call `TakeEvents()` itself. Linux and
Windows build and run the unit/headless sample suites in hosted CI; the per-OS
manual checklist (resize/DPI, focus, fullscreen, controller, audible audio) is
still pending (macOS is unsupported, ADR 0012).

## Render device

`Engine::Render::RenderDevice` owns the GL 3.3 draw state for one `Window`.
`Shader`, `VertexBuffer`, `IndexBuffer`, `Texture2D`, and `Framebuffer` are
move-only RAII objects; construct and destroy them on the main thread while the
window's context is current, and destroy them before the device or window.
`RenderDevice` also owns a dynamic vertex array, applies vertex layouts, and
submits `Draw` calls. Shader compile/link failures return an invalid object,
keep the compiler/linker message in `Shader::GetError()`, and log the failing
GLSL lines with source-line context. Resource creation and draw calls check
`glGetError` and log failures.

`RenderDevice` exposes draw-call, state-change, and error counters. The static
`GetLiveResourceCount()` covers programs, buffers, textures, framebuffers,
renderbuffers, and vertex arrays; it must be zero after teardown. `Framebuffer`
provides an RGBA8 colour attachment and a depth renderbuffer with readback for
image tests.

`RenderTests` renders a coloured triangle and a textured quad into an offscreen
framebuffer, compares pixels with tolerance, checks shader-error diagnostics,
and verifies the zero-live-resource condition. It is labelled `graphics` (and
`render`) and exits 77 without a display. CI sets `LIBGL_ALWAYS_SOFTWARE=1` so
the image path runs on Mesa llvmpipe under Xvfb; the local evidence also
exercises llvmpipe on a real display. Never compare exact pixel values.

## Assets

`Engine::Assets::AssetManager` resolves an asset root in this order:
`ENGINE_ASSET_ROOT`, `assets/` beside the executable, `share/GameEngine/assets`
relative to the executable, then `assets/` under the working directory. A
packaged game therefore finds its own content from any working directory. Pass
an explicit root in tests. `ResolvePath` rejects empty/absolute paths, `..`
components, and canonical targets that escape the root, including symlinks.

`Load<TextureAsset>`, `Load<TextAsset>`, and `Load<JsonAsset>` return typed
generation-checked handles. The cache counts references: `Release` drops one
reference and destroys the asset at zero; `Unload` destroys it immediately and
invalidates every handle; stale and double releases return false. PNG/JPEG are
decoded by vendored stb_image, text and shader source files use the text loader,
and JSON is parsed by vendored picojson into dotted scalar paths
(`nested.hp`, `items.0`). Failures produce a valid placeholder handle with
`IsPlaceholder()==true` and a logged `GetError()`.

`TextureAsset` owns a `Render::Texture2D`; destroy the asset manager before the
render device and window. `RenderTests` loads a PNG and JPEG and renders the PNG,
then feeds truncated/random image inputs through the real decoder under
ASan/UBSan. `EngineTests` covers path traversal, handles, cache generations,
double release, missing files, JSON, and shutdown.

## 2D rendering

`Render2D::SpriteBatch` accumulates `SpriteDraw` commands and sorts them by
ascending layer and order, with submission order breaking ties. It issues one
indexed draw per contiguous group with the same layer, blend mode, and texture.
Alternating textures or blend modes can therefore increase draw calls.
`GetLastDrawCallCount()` is the batching regression signal.
Sprites carry source/destination rectangles, tint, rotation, origin, flips, and
alpha/additive blend. `TextureAtlas` names source rectangles in a shared
texture.

`Camera2D` uses a virtual resolution and centres an aspect-preserving viewport.
With integer scaling enabled, it uses `floor(min(window/virtual))` when that is
at least 1 and letterboxes the remainder; smaller windows use the largest
fractional fit. The policy is tested for 1280×720 and 1000×700 around a
320×180 virtual canvas. `ScreenToWorld`/`WorldToScreen` use the same viewport.

`TilemapRenderer` builds static geometry in 16×16-tile chunks and draws one
call per non-empty chunk. `TextRenderer` bakes the vendored public-domain
font8x8 table into a nearest-filtered bitmap atlas. `DebugDraw` supplies lines,
filled/outlined rectangles, and text through the batch. `TiledLoader` imports
orthogonal Tiled JSON with embedded tilesets, array tile data, tile layers, and
object layers; external TSX and compressed data are rejected with an error.

`Render2DTests` covers batching/sorting, tint/flip, camera scaling, bitmap
text, debug primitives, Tiled import, the committed `sample-map-reference.png`
comparison, and a 10,000-sprite baseline (printed as `stress_10000_ms`, not a
performance gate). It is labelled `graphics`/`render2d` and exits 77 without a
display.

## Scene, entities, and serialization

P09 uses the in-house sparse-set model recorded in
[ADR 0001](adr/0001-entity-model.md), not EnTT. `Scene` owns 1-based
`Entity { index, generation }` handles and dense component pools for
`Transform2D`, `Sprite`, `TilemapRef`, `Camera`, `Tag`, `Transform3D`,
`Hierarchy`, `Identity`, and `EntityRef`. Destruction removes components,
increments the generation, and recycles the index; stale handles return null.
`View<T>()` returns a handle copy so callers can destroy while iterating.
Systems are registered as `FixedUpdate` or `Update` and run in registration
order. `EventBus` publishes typed events and copies matching handlers before
dispatch, so handlers may subscribe/unsubscribe safely.

`SceneSerializer` writes a canonical, fixed-order JSON scene with
`format: "GameEngine.Scene"`. Fields are emitted only for present components.
Version 1 is the 2D format, version 2 adds `Transform3D` and index-based
`Hierarchy` parents, and version 3 is written only when persistent identity
data is present: every entity then has an `Identity`, and `Hierarchy` parents
and `EntityRef` targets are stored by persistent ID instead of array index.
Persistent IDs (`Scene/Identity.hpp`) are 1–128 bytes of `[A-Za-z0-9_.:-]`;
`FindByIdentity`/`Resolve` scan the live identity components without allocating
so edits through mutable component references are immediately visible.
`RemapIdentities` applies template
ID mappings transactionally. Versions 1–3 are readable; newer versions fail
with a clear error and are never silently downgraded. Fixtures are
`tests/assets/scene-v1.json` and `tests/contracts/migrations/scene-v{1,2,3}.json`;
`MigrationContractTests` also covers deterministic resave, duplicate/cycle
rejection, parent preservation on reorder, template remapping, save v1 and
input-bindings v1. `SceneManager` loads through the asset cache, keeps the old
scene if a transition fails, and unloads scenes and asset references before
shutdown.

## Diagnostics, assertions, and test seams

`Engine::Core/Log` provides `Trace`, `Debug`, `Info`, `Warning`, `Error`, and `Fatal` levels with a process-global sink. The default sink writes to stderr; `Log::SetSink` replaces it and `Log::ResetSink` restores the default. Level filtering is inclusive and defaults to `Info`. Logging never throws: formatting, allocation, and sink failures are contained, including inside GLFW C callbacks. The sink is not synchronized; the engine remains main-thread only.

`ENGINE_ASSERT(condition)` is a debug assertion. Under `NDEBUG` it compiles out and does not evaluate the condition. `ENGINE_VERIFY(condition)` always evaluates and fails in every configuration. Both route through `Log::FatalMessage`, which logs the file/line expression, prints a stack trace where the platform provides `execinfo.h`, and aborts. The fatal handler is not a signal handler and is not async-signal-safe.

Test-only state lives behind `src/Engine/Testing/TestSeams.hpp` and is compiled only into `EngineTests` with `ENGINE_TESTING`. It is not installed. The native-backing failure hook and countdown live in the test target, not the shipping library; the benchmark uses the public `Memory::GetLiveBackingCount()` diagnostic instead of a private header. `cmake/CheckInstalledHeaders.cmake` rejects the test-only seam symbols (`InitMemoryForTesting`, `SetBackingFailureCountdown`, `ResetBackingFailureCountdown`, `FailNextAtomicWrite`, `ResetAtomicWriteFailure`, `s_ActiveInputSystem`) in an installed include tree. The check also fails if a listed symbol is absent from the source tree, so renaming a seam cannot silently disarm it, and if the installed tree holds no headers, so an empty glob cannot pass vacuously.

## Tests and quality

EngineTests links a deterministic fake GLFW/viewport implementation only into the test executable. It does not certify a native driver. Tests cover failure injection through actual allocation sites, platform acquisition errors, hooks, clock/poll ordering, input boundaries, memory lifecycle, logging/sink filtering, and the frame arena. Test-only seams live in `src/Engine/Testing/TestSeams.hpp` and are compiled only into EngineTests with `ENGINE_TESTING`; they are not installed. AllocationProbe replaces new/delete only in EngineTests. Real Sandbox and FoundationBench link the real GLFW library.

`engine-tests` runs 85 cases; `engine-assertion-failure` is a separate CTest wrapper that verifies the fatal assertion/verification path emits its message and aborts. `GraphicsLifecycleTest` is the real-platform counterpart: it constructs and destroys a real Application (window, OpenGL context, input, and Memory service) 100 times. `RenderTests` adds offscreen triangle, textured-quad, shader-error, and resource-counter image tests. `Render2DTests` adds batching, camera, bitmap text, debug draw, Tiled/tilemap reference-image, and 10k-sprite tests. All graphics executables exit 77 when neither `DISPLAY` nor `WAYLAND_DISPLAY` is set so a headless `ctest` records a skip; CI runs them under Xvfb on Mesa llvmpipe.

Run `EngineTests --list` for cases; `--suite=log`, `--suite=memory`, `--suite=input`, `--suite=application`, `--suite=assets`, and `--suite=scene` select suites. Unknown/no matching selections fail. `--intentional-failure` must return 1 in Debug and NDEBUG Release. CTest timeouts are 30 seconds for `engine-tests` and `engine-assertion-failure`, 60 seconds for `render-core`, 120 seconds for `render2d-core`, and 120 seconds for `graphics-window-lifecycle`. Every public header is compiled as the first include in an independent target with propagated dependencies.

After installing to a stage, verify the installed-header seam policy:

```sh
cmake -DINSTALL_PREFIX=<stage> -P cmake/CheckInstalledHeaders.cmake
```

Test labels separate the deterministic suite from display-dependent coverage:

```sh
ctest --preset ci-debug --no-tests=error          # unit label
ctest --preset ci-release --no-tests=error        # unit label
ctest --preset ci-sanitize --no-tests=error       # unit label
ctest --preset ci-clang-debug --no-tests=error    # unit label
ctest --preset ci-clang-sanitize --no-tests=error # unit label
ctest --preset ci-graphics --no-tests=error       # graphics label; use a display or xvfb-run
```

Warnings: GCC/Clang Wall, Wextra, Wpedantic, Wconversion, Wsign-conversion, Wshadow; opt-in ENGINE_WARNINGS_AS_ERRORS affects authored targets only. Format policy is clang-format 18 with `.clang-format`; see [Formatting](#formatting). The CI format job runs the pinned gate once, separately from the build matrix.

For the P23-P25 streaming and sandbox subset without a hosted runner, run:

```sh
python3 scripts/local_sandbox_gate.py --config Debug
python3 scripts/local_sandbox_gate.py --config Release --smoke-frames 120
```

The script configures with tests and samples enabled, builds `StreamingPolicyTests`, `StreamingTests`, `AITests`, `OpenWorldSandboxTests` and `OpenWorld` with warnings as errors, and runs the four display-independent CTest entries (`streaming-policy`, `world-streaming`, `ai`, `openworld-traversal`). It uses a fresh directory under `build/` unless `--build-dir` is given, keeps `streaming-sandbox.xml` for evidence, and accepts `--cmake`/`--vcpkg-root` when those tools are not on PATH. On Windows it needs VS 2022 and vcpkg GLFW for x64-windows; `--smoke-frames N` additionally runs the real-OpenGL OpenWorld autopilot with strict budgets and resource checks. Windows Smart App Control or an Application Control policy can refuse newly built unsigned test executables (`BAD_COMMAND` / `Not Run` in CTest), which is an OS policy rather than a test failure.

CI defines these job families:

- `linux (Debug|Release|Sanitize)`: GCC with `ENGINE_WARNINGS_AS_ERRORS=ON`, the unit suite run twice, and the negative runner controls. Release also runs five benchmarks, installs and relocates the package consumer, runs the installed-header seam check, builds and tests the source archive, and uploads the benchmark CSVs as the `foundation-benchmark-csv` artifact.
- `clang (Debug|Sanitize)`: the same unit suite with Clang and `-Werror`.
- `windows (MSVC Debug)`: vcpkg GLFW, CMake/Visual Studio Debug, the unit label, and a Release `Scene3D` package structurally verified with `--verify-structure` (hosted Windows runners are not a certified OpenGL 3.3 target, so the packaged run remains a manual check).
- `format`: one dedicated clang-format 18 gate.
- `graphics`: the real-platform lifecycle test (including the GPU-ownership cycles), the software-rendered image and GL-state tests, the 2D sprite/tilemap/text/reference-image tests, and the 120-frame Sandbox smoke plus screenshot under Xvfb. `LIBGL_ALWAYS_SOFTWARE=1` selects Mesa llvmpipe.
- `platformer slice`: the recorded playthrough, real-binary replay, tutorial checks, a 30-minute simulated soak, a frame-time capture, and a static-runtime package verified from a fresh directory.
- `3D slice (Release, Mesa)`: Lantern Yard playthrough and replay, 3D tutorial checks, simulated soak, frame-time capture, and package verification.
- `P23-P25 sandbox (Release, Mesa)`: vehicles, navigation, AI, IK, advanced rendering/audio and OpenWorld traversal, baselines, and package verification.
- `devui (developer build, Mesa)`: all tests including DevUI, hot reload and graphics, plus the positive control that ImGui stays out of the engine library.
- `whole suite (ThreadSanitizer)`: every instrumented engine and developer test, including real graphics, jobs, Lua, streaming and audio.
- `3D import and images (ASan+UBSan, Mesa)`: the glTF corpus, physics3d, animation3d and audio tests under sanitizers.
- `world streaming (two-hour soak)`: manual-dispatch residency soak.
- `fedora 43 (clean, no static runtime archive)`: issue #18 as a regression. A clean `fedora:43` container without `libstdc++-static` builds and tests Release with `-Werror`; the `package` preset must fail at configure there and succeed after the archive is installed.
- `graphics (designated GL host)`: optional, see below.

### CI gates

ENG-P0-006: every job that runs CTest writes JUnit (`ctest --output-junit`) and runs `scripts/ci_summary.py`, which publishes the job label, tested head commit SHA (plus the separate checkout/merge SHA used by pull-request checkouts), host, configuration from `CMakeCache.txt` (compiler, build type, sanitizer/static-runtime/warning options) and the actual passed/failed/skipped/total counts to the job summary and a JSON evidence artifact. A missing or unreadable JUnit report is recorded as a clean gate failure instead of a traceback. It fails the job on any failed test, on fewer tests than the job's minimum (an empty selection), on any skipped test in the `graphics`, `platformer`, `scene3d` and designated jobs (required graphics must really run), and on any non-empty ASan/UBSan/LSan/TSan log (sanitizer jobs set `log_path` and upload the logs). Unit suites run twice in each job (`--repeat until-fail:2`). Locally:

```sh
ctest --test-dir build/debug -L unit --output-junit "$PWD/build/debug/unit.xml"
python3 scripts/ci_summary.py --label local-debug --build-dir build/debug \
  --junit build/debug/unit.xml --min-tests 6
```

A release candidate needs two complete green runs of this workflow on the same commit, plus the per-OS checks the CI cannot provide (physical GPU, audio device, controller). Supported platforms are Linux and Windows; macOS is unsupported for now and has no job ([ADR 0012](adr/0012-support-matrix-ci-and-save-compatibility.md)).

#### Local gate (reproducing the workflow locally)

Hosted GitHub Actions are the primary gate; `scripts/ci_local.py` remains available to reproduce the workflow's jobs locally (ADR 0012). It reads `.github/workflows/ci.yml` and runs each job on a fresh clone of the commit under GitHub's step rules (shells, `GITHUB_ENV`, job env, skipping after a failure, `if: always()`, matrix conditions, timeouts): the Linux jobs in podman (or docker) containers of `scripts/ci_local.Containerfile` (digest-pinned Ubuntu 24.04 plus the hosted runner's preinstalled tools, built on first use) and `fedora:43`; the Windows job directly on a Windows host; the designated-GPU job directly on the host when `ENGINE_GL_RUNNER` is passed. Commit first: uncommitted changes are not tested.

```sh
python3 scripts/ci_local.py --self-test                    # check the runner's step rules
python3 scripts/ci_local.py --out build/ci-local/run-1    # Linux jobs, on the Linux reference machine
python3 scripts/ci_local.py --out build/ci-local/gpu-1 --only "graphics (designated GL host)" \
  --var 'ENGINE_GL_RUNNER=["self-hosted","linux","gl"]'    # same machine: real GPU and display
```

On the Windows reference machine (Visual Studio 2022 with the C++ workload; vcpkg, CMake, PowerShell 7 (`pwsh`), git and Python 3 with PyYAML on `PATH`; `VCPKG_INSTALLATION_ROOT` set to the vcpkg root, as on GitHub's Windows runners) the same command runs the Windows job:

```powershell
python scripts/ci_local.py --out build/ci-local/windows-1
```

Each run writes `results.json` (commit, host, runner image ID, every step's outcome), one log per job, the `ci_summary.py` summaries and the uploaded artifacts, and exits non-zero if any job failed. A release candidate needs two complete green runs of every applicable job (Linux jobs, Windows job, designated-GPU job) on the candidate commit, committed as evidence under `.agents/evidence/`; every other pull request needs one green run of the Linux jobs on its head. Hosted runs remain the primary gate; the local runner reproduces them for review and offline evidence.

Runner trust: every job above uses GitHub-hosted runners. A real-GPU host can be designated by setting the repository variable `ENGINE_GL_RUNNER` to its runner labels as JSON (for example `["self-hosted","linux","gl"]`); the `designated-graphics` job then runs the graphics label there and requires zero skips. That job never runs for pull requests from forks, so unreviewed code cannot reach the trusted machine; keep "Require approval for all outside collaborators" enabled for workflows as well.

CI runs on every pull request, on pushes to `main`, and on manual dispatch. Hosted
runs use GitHub-hosted runners; ADR 0012 records the platform support matrix
and the CI decisions, and `scripts/ci_local.py` above can reproduce the Linux
and Windows jobs locally. The workflow itself does not weaken any check. Local
evidence is retained under `.agents/evidence/`. CI dependency installation
occurs only on disposable GitHub runners and containers. Virtual graphics is
not physical GPU/controller coverage. Failures and unavailable graphics
infrastructure must stay visible.

`main` is protected with a pull request requirement, strict required checks for the jobs above, and no force pushes or deletions. This is a single-maintainer project (Q8), so the human-review requirement uses the roadmap's documented substitute: a self-review against the PR checklist with a 24-hour cooling period, recorded in the PR. Add a second reviewer to the rule when one exists.

## Consumers and source package

`tests/consumer` supports `-DENGINE_SOURCE=<absolute source root>` for add_subdirectory and otherwise uses find_package(GameEngine). Configure an ordinary Release build, install with `cmake --install <build> --prefix <stage>`, relocate the stage, then set the relocated path in the consumer's CMAKE_PREFIX_PATH alongside its dependency prefix. Build and run `consumer`; no engine source path is allowed in exported usage requirements. Tests are excluded from installed headers.

`python3 scripts/source_archive.py` creates `build/GameEngine-0.1.0-source.tar.gz` from explicit authored roots, including authored files regardless of Git tracking state, excluding .tools/build/.git/audit outputs and local private roots. This is a validation candidate, not an authorized or licensed release. The existing audit evidence is preserved locally. Use the script rather than ad-hoc file lists so removed paths cannot reappear in a candidate.

## Worker and scripting contracts (P20–P22)

[Jobs, scripting and world streaming](jobs-scripting-streaming.md) documents
ownership, limits, cooking and the reference workload. Logger calls serialize;
sinks must not block waiting on other logging jobs. Independent allocator
instances can belong to workers; the global Memory service, frame arena, cache,
Profiler and scene remain confined to the control thread. Never capture GPU/cache
objects in decode jobs. A job must not wait for work in its own bounded pool.

Run the whole TSan suite, including DevUI and a real context:

```sh
cmake -S . -B build/tsan -DCMAKE_BUILD_TYPE=Debug -DENGINE_ENABLE_TSAN=ON -DENGINE_BUILD_DEVUI=ON
cmake --build build/tsan --parallel 2
TSAN_OPTIONS=halt_on_error=1 LP_NUM_THREADS=0 LIBGL_ALWAYS_SOFTWARE=1 xvfb-run -a ctest --test-dir build/tsan --output-on-failure --no-tests=error
```

`LP_NUM_THREADS=0` isolates Mesa's uninstrumented raster queue; engine, Jolt and
audio workers still run and no reports are suppressed. Keep a separate normal
driver run for visual validation. The checked Jolt completion overlay is required
for 5.6.0; do not remove it or suppress that race.
