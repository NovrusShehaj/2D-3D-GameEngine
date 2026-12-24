# GameEngine

A C++17 **experimental engine foundation** with an engine-owned window/input layer, OpenGL 3.3 rendering, 2D sprites/tilemaps/text, kinematic 2D collision, miniaudio playback, typed assets, scene serialization and a gameplay framework (input actions with rebinding, animation state machines, state stack, saves, camera follow, UI, particles). `Platformer2D` ("Lumen Leap") is the two-level 2D vertical slice. The 3D path adds glTF models, metallic-roughness PBR, HDR tone mapping, directional/spot shadows, image-based lighting, post processing, culling, instancing, Jolt rigid bodies/characters and GPU skeletal animation. `PhysicsAnimation3D` demonstrates physics, animated characters and spatial audio; `RenderShowcase3D` demonstrates the renderer. `Scene3D` ("Lantern Yard") is the third-person 3D vertical slice: lights and shadows, physics props, an animated character, triggers, spatial audio, menus, a HUD and checkpoint saves. Developer tools: a CPU profiler, GPU timer, log history and asset/shader/scene hot reload in the engine, plus an optional Dear ImGui overlay (`-DENGINE_BUILD_DEVUI=ON`, excluded from shipping builds). P20–P22 add a bounded job pool, asynchronous asset decoding with main-thread uploads, sandboxed Lua gameplay, packed archives, streamed terrain cells, LOD/HLOD and origin rebasing (`StreamingFlythrough`). P23–P25 add Jolt wheeled vehicles, Recast/Detour navigation streamed with the world, behaviour trees, crowd and traffic simulation with level of detail, foot IK, clustered lighting for hundreds of lights, SSAO/SSR/reflection probes, volumetric fog, time of day and weather, occlusion culling, reverb zones and sound occlusion, and `OpenWorld`, a 4 km sandbox prototype with a town, a drivable car, traffic, pedestrians and a day/night cycle. The public API contains no platform or graphics headers. **Release Gates A, B and C have not passed.**

## Status and dependencies

This is not a production release. The stabilization milestone (ENG-P0/P1) closed the audit's data-loss, state-integrity, physics, timing and GL-lifecycle findings; Linux code-level, fault-injection, asset-fuzz, scene round-trip, lifecycle, and software-rendered 2D/3D image tests pass in GCC/Clang Debug, Release and sanitizer configurations, as recorded in [the release notes](docs/release.md). Supported platforms are Linux and Windows; macOS is unsupported for now ([ADR 0012](docs/adr/0012-support-matrix-ci-and-save-compatibility.md)). Hosted CI runs Linux, Windows and the Fedora container on GitHub-hosted runners; `scripts/ci_local.py` can run the same jobs locally. The per-OS manual checklist has not executed. Physical window/GPU/controller behavior beyond the image tests and other operating systems remain unverified where listed there.

Required: CMake **3.21+** (preset schema 3), a C++17 compiler, GLFW 3.3+, and OpenGL development headers/library. Sandbox requests **OpenGL 3.3 core** by default; glad is vendored for function loading. Current platform dependencies are installed system-wide or supplied through `CMAKE_PREFIX_PATH`. Future non-system dependencies follow [THIRD_PARTY.md](THIRD_PARTY.md): small libraries are vendored with their licences, larger ones use `FetchContent` pinned to a full commit hash, and floating versions are not accepted. Jolt 5.6.0 uses a hash-verified full-commit FetchContent archive; initial configuration needs network or the offline source override documented in `third_party/jolt/README.md`. Distribution is static only.

## Start here

- [Getting started](docs/getting-started.md): build, test, play the 2D and 3D vertical slices, package them.
- [2D tutorial](docs/tutorial-platformer.md): a minimal platformer in about 150 lines.
- [3D tutorial](docs/tutorial-3d.md): an animated third-person character, physics and a trigger in about 200 lines.
- [Developer tools](docs/devtools.md): profiler, hot reload and the optional DevUI overlay.
- [Jobs, Lua and world streaming](docs/jobs-scripting-streaming.md): API contracts, cooking, budgets and the streaming fly-through.
- [Vehicles, navigation, AI, advanced rendering and the OpenWorld sandbox](docs/sandbox.md).
- [API overview](docs/api-overview.md): what each public header is for.

## Build, test, run

With dependencies discoverable by CMake:

```sh
cmake --preset debug
cmake --build --preset debug --parallel 2
ctest --test-dir build/debug --output-on-failure --no-tests=error
./build/debug/Sandbox --frames 120 --metrics
```

The graphics tests and Sandbox need a working display and OpenGL driver. Use `LIBGL_ALWAYS_SOFTWARE=1` to exercise Mesa llvmpipe; without a display, the real-context tests exit 77 and CTest records a skip. Exit 1 from Sandbox is a failure, not a headless pass. Omit `--frames` for an interactive window; Escape closes it. `--metrics` prints frames divided by wall-clock seconds once at shutdown. `--screenshot PATH` writes the first rendered frame as a binary PPM. Idle output is otherwise silent.

Release and sanitizer configurations:

```sh
cmake --preset release
cmake --build --preset release --parallel 2
ctest --test-dir build/release --output-on-failure --no-tests=error
cmake --preset sanitize
cmake --build --preset sanitize --parallel 2
ctest --test-dir build/sanitize --output-on-failure --no-tests=error
```

Sanitizers require the GCC/Clang ASan and UBSan runtime libraries in addition to a compiler. See the [development guide](docs/development.md) for dependency installation, non-standard prefixes, consumer/package commands, and the formatting gate. Builds and tests use fresh generated directories; historical `build/` bytes are not a build input.

## Minimal application

```cpp
#include <Engine/Core/Application.hpp>
class Demo final : public Engine::Application {
public:
    Demo() : Application(Engine::Config{}) {}
    void Update(float) override { Close(); }
};
int main() { Demo app; app.Run(); }
```

One Application (and one window/GL context) may be alive at a time. Platform, scene, cache and GPU operations belong to the main thread. Jobs operate on private CPU data; logger operations and independent packed-archive reads support workers. `Run()` is allowed once. `Shutdown()` runs only after Initialize returns successfully; derived resources should use RAII so a throwing Initialize is safe. Input borrows expire when Run finishes; the window, GL context and memory service are released when the application is destroyed, after the derived class's members, so RAII GPU objects are always deleted while their context is live (a GPU object that outlives the window is never deleted with GL; `RenderDevice::GetOrphanedReleaseCount()` reports it). See [public contracts](docs/development.md).

## Diagnostics and memory

`Engine::Log` provides level-filtered logging with a pluggable sink and a default stderr sink. `ENGINE_ASSERT` is compiled out under `NDEBUG`; `ENGINE_VERIFY` always checks. Fatal failures log their file/line and abort after a stack trace where the platform supports one.

`Application::Config::memory` sets the linear and pool allocator sizes. The linear allocator is a per-frame scratch arena cleared at the start of every frame; use the pool or heap for state that outlives a frame. Test-only seams are not installed with the public headers.

`FixedUpdate` runs from an accumulator at `Config::fixedUpdateRate` (default 60 Hz) with a `maxCatchUpSteps` budget; `Update` remains variable-step and `GetInterpolationAlpha()` is available for rendering. Minimized or paused frames wait for events instead of spinning, and an optional frame limiter is available when vsync is off.

## Repository

- `include/Engine`, `src/Engine`: application, platform, 2D/3D renderers, asset cache/loaders, scene/entity/serialization, input, memory, diagnostics, and separate test runner.
- `docs/adr`: architecture decisions; see the P09 entity-model ADR.
- `samples/Sandbox`: textured-quad sample; `samples/Platformer2D` and `samples/Scene3D`: the 2D and 3D vertical slices; `samples/TutorialPlatformer`, `samples/Tutorial3D`: tutorial programs; `samples/RenderShowcase3D`: imported models, lighting, shadows and post; `samples/common`: optional DevUI wiring; `samples/StreamingFlythrough`: streamed terrain/LOD/HLOD; `samples/OpenWorld`: the P25 sandbox prototype; `tools/AssetCooker`: offline packed-world generation; `benchmarks`: CPU measurement harness and `RenderFeatureBench` (P24 per-feature GPU/CPU cost).
- `tests/assets`: Tiled sample map, tileset, reference image, and versioned scene fixture.
- `tests/render`, `tests/render2d`, `tests/render3d`, `tests/graphics`, `tests/consumer`, `cmake`: software-rendered image tests, real-context lifecycle, consumer validation, and install/export configuration.
- `docs`, `.github/workflows`: development, performance, release, and CI guidance.
- [`.agents/ENGINE_PRODUCTION_READINESS_AUDIT_AND_ROADMAP.md`](.agents/ENGINE_PRODUCTION_READINESS_AUDIT_AND_ROADMAP.md): current audit and engineering roadmap (ENG phases; milestone 1, the Phase 0–1 stabilization, is implemented with evidence in `.agents/evidence/eng-p0-p1/`); [`.agents/production-readiness-master-roadmap.md`](.agents/production-readiness-master-roadmap.md): the earlier P00–P25 phase roadmap and its evidence; [`docs/integration.md`](docs/integration.md): how the 3D stack was integrated into `main`; [`.cursor`](.cursor): preserved audit, progress, and completion evidence.
- [LICENSE](LICENSE), [THIRD_PARTY.md](THIRD_PARTY.md), [CHANGELOG.md](CHANGELOG.md), [CONTRIBUTING.md](CONTRIBUTING.md): licensing, dependency attribution, change history, and contribution rules.

Contributions should build Debug/Release, run headless tests, add failure-path regressions, and follow the warning/format policy in [development](docs/development.md). Read [CONTRIBUTING.md](CONTRIBUTING.md) for branch, review, dependency, and security rules; [CHANGELOG.md](CHANGELOG.md) records notable changes. [Performance](docs/performance.md) reports measurements without FPS promises. [Release notes](docs/release.md) list compatibility changes and outstanding gates.

## Licensing

GameEngine is released under the [MIT License](LICENSE), copyright (c) 2026
Novrus Shehaj. Third-party dependencies retain their own licences. See
[THIRD_PARTY.md](THIRD_PARTY.md) for the acquisition policy and current
inventory, and [`docs/dependency-notices/`](docs/dependency-notices/) for the
copied upstream notices. The secret-content scan result is recorded in
[`docs/security-scan.md`](docs/security-scan.md).

Physics and audio usage, sample, limits and validation: [Physics2D and audio](docs/physics-audio.md).

3D import, PBR, shadows, post processing and sample: [3D rendering](docs/render3d.md).

Gameplay framework decisions: [ADR 0006](docs/adr/0006-gameplay-framework.md).

Physics, animation, spatial-audio contracts and sample commands: [3D physics and animation](docs/physics-animation3d.md).
