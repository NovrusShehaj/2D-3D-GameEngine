# GameEngine

A C++17 **experimental engine foundation**: one GLFW window, keyboard/mouse/gamepad input, and linear/pool allocators. Sandbox clears an OpenGL framebuffer. **2D/3D drawing, ECS, assets, custom math, physics, audio, scripting, and an editor are absent.** GLM supplies vector types.

## Status and dependencies

This is not a production release. Linux CPU tests pass on the configuration recorded in [the release notes](docs/release.md). Physical window/GPU/controller behavior, other operating systems, remote CI, sanitizer execution, and formatting remain unverified where listed there. A GLFW null platform does not verify graphics support.

Required: CMake **3.21+** (preset schema 3), a C++17 compiler, GLFW 3.3+, GLM, and OpenGL development headers/library. Sandbox requests **OpenGL 3.3 core** by default. Dependencies must already be installed or supplied through `CMAKE_PREFIX_PATH`; configuration never downloads them. Distribution is static only.

## Build, test, run

With dependencies discoverable by CMake:

```sh
cmake --preset debug
cmake --build --preset debug --parallel 2
ctest --test-dir build/debug --output-on-failure --no-tests=error
./build/debug/Sandbox --frames 120 --metrics
```

The last command needs a working graphics platform; exit 1 is a failure, not a headless pass. Omit `--frames` for an interactive window; Escape closes it. `--metrics` prints frames divided by wall-clock seconds once at shutdown. Idle output is otherwise silent.

Release and sanitizer configurations:

```sh
cmake --preset release
cmake --build --preset release --parallel 2
ctest --test-dir build/release --output-on-failure --no-tests=error
cmake --preset sanitize
cmake --build --preset sanitize --parallel 2
ctest --test-dir build/sanitize --output-on-failure --no-tests=error
```

Sanitizers require GCC/Clang runtime libraries as well as a compiler. The checked-in [development guide](docs/development.md) gives this workspace's exact local dependency overrides, consumer/package commands, and blocked-command evidence. Builds and tests use fresh generated directories; historical `build/` bytes are not a build input.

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

One Application may be alive at a time. All engine/platform operations belong to the main thread. `Run()` is allowed once. Native resources are cleaned up on failure and on destruction without Run. `Shutdown()` runs only after Initialize returns successfully; derived resources should use RAII so a throwing Initialize is safe. Input/window borrows expire when Run finishes or the application is destroyed. See [public contracts](docs/development.md).

## Repository

- `include/Engine`, `src/Engine`: application, input, memory, and separate test runner.
- `samples/Sandbox`: clear-color sample; `benchmarks`: CPU measurement harness.
- `tests/consumer`, `cmake`: consumer validation and install/export configuration.
- `docs`, `.github/workflows`: development, performance, release, and CI guidance.
- `.cursor`: preserved audit, progress, completion evidence.

Contributions should build Debug/Release, run headless tests, add failure-path regressions, and follow the warning/format policy in [development](docs/development.md). [Performance](docs/performance.md) reports measurements without FPS promises. [Release notes](docs/release.md) list compatibility changes and outstanding gates.

## Licensing

**BLOCKED: owner confirmation required.** The earlier README said MIT, but no LICENSE establishes a grant or attribution. No license or ownership has been invented; this repository is not cleared for distribution. See dependency notices and remaining decisions in [release notes](docs/release.md).
