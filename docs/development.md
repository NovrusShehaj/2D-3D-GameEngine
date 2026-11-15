# Development and public contracts

## Build from a fresh clone

Everything below needs only a C++17 compiler, CMake 3.21+, a formatter, and installed GLFW 3.3+/GLM/OpenGL development packages. No repository-local tool tree is required. Current platform dependencies are installed system-wide or supplied through `CMAKE_PREFIX_PATH`; future non-system dependencies follow [THIRD_PARTY.md](../THIRD_PARTY.md): vendored small libraries or `FetchContent` pinned to a full commit hash. Floating versions are not accepted.

Install the dependencies for your platform, then build. On Debian/Ubuntu:

```sh
sudo apt-get install -y libglfw3-dev libglm-dev libgl1-mesa-dev clang-format-18
```

On Fedora:

```sh
sudo dnf install -y glfw-devel glm-devel mesa-libGL-devel clang-tools-extra
```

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

Formatting uses `clang-format` 18 exactly; `python3 scripts/format.py --check` fails closed (exit 2) when it is unavailable.

Historical command-level evidence from the original completion session, including arguments, exit codes and logs, is in `.cursor/evidence/commands.json`. That session used a local `.tools/` tool tree on a different machine; it is retained as a record and is not required to build.

Submission, review, dependency, security, and release rules are in
[CONTRIBUTING.md](../CONTRIBUTING.md). Dependency acquisition and attribution
are in [THIRD_PARTY.md](../THIRD_PARTY.md); the secret-scan result is in
[security-scan.md](security-scan.md); version and tag rules are in
[release.md](release.md).

## Architecture

Engine owns one main-thread Application, its window, InputSystem and Memory service. Copy/move ownership is forbidden. Callbacks detach before input/window destruction; the window user pointer belongs to Application. Standalone InputSystem borrows a live window and owns its callbacks exclusively. A second InputSystem or Application is rejected. Methods are not synchronized; calling from another thread violates the contract.

`Run`: Initialize → BeginFrame → poll → finalize input → Update → Render/swap → Shutdown. Close during poll skips hooks. Render/swap require a context and positive framebuffer size; minimized frames skip Update too. Unfocused pause is optional and keeps polling; elapsed paused time is discarded. Double clock samples produce nonnegative deltas capped at 0.25 seconds. This is variable-step timing, not deterministic simulation. Shutdown is invoked once only if Initialize completed; the first hook exception is rethrown after unconditional native cleanup. Derived RAII members must clean partially initialized user resources. `GetInputSystem` throws after Run; window becomes null, context availability false, GetTime returns zero.

Keyboard/mouse held state includes the press frame; both edge flags can be true for a tap within one poll. BeginFrame expires edges. Repeat does not create new edges. Focus loss clears held/edge state and disables text. Mouse samples initial cursor and accumulates motion/scroll; cursor mode targets its borrowed owner. Invalid indices return released/zero/false as appropriate. Text is UTF-8, limited to 4096 bytes per frame, never splits a scalar, rejects surrogates and values above U+10FFFF, ignores disabled appends, and exposes overflow/invalid flags. BeginFrame/Clear reset text and flags. Allocation failure drops the whole scalar and sets overflow; it cannot escape the callback.

Gamepad slots retain their object identity until InputSystem destruction. GetGamepad(id) returns null for absent/invalid/failed devices; GetFirstGamepad chooses the lowest available ID. Retained borrows reset buttons/axes on disconnect/failed fetch and remain valid through reconnect. Unsupported joysticks are excluded. Names are refreshed on connection, not every frame.

Linear allocation supports power-of-two alignment by padding the actual backing address; it returns null if size plus padding cannot fit. Zero size returns null, zero capacity is valid. Pool construction requires positive object size, power-of-two alignment no greater than max_align_t, and at least one slot. Stride also aligns free-list pointers. Allocate() uses the configured contract; explicit Allocate(size, alignment) rejects zero/oversized/incompatible requests. Invalid/null/interior/foreign/double frees leave state unchanged. One byte of occupancy metadata per slot makes frees constant time. Neither allocator destroys caller objects. Destroy placement objects before Clear; Clear invalidates every borrow, resets usage and preserves peak. Memory Init is transactional, rejects repeated Init, and Shutdown is idempotent; service getters return null outside its lifetime.

No engine factory is exposed: Sandbox constructs its local derived type directly. API compatibility breaks include optional gamepad pointer lookup, explicit BeginFrame, bounded UTF-8 text, stricter allocations, noncopyable ownership, one-shot Run, and CMake 3.21 minimum.

## Tests and quality

EngineTests links a deterministic fake GLFW/viewport implementation only into the test executable. It does not certify a native driver. Tests cover failure injection through actual allocation sites, platform acquisition errors, hooks, clock/poll ordering, input boundaries, and memory lifecycle. Internal backing allocation counters live in `src/Engine/Memory/Backing.hpp`; tests alone change the failure countdown. AllocationProbe replaces new/delete only in EngineTests. Real Sandbox and FoundationBench link the real GLFW library.

Run `EngineTests --list` for cases; `--suite=memory`, `--suite=input`, and `--suite=application` select suites. Unknown/no matching selections fail. `--intentional-failure` must return 1 in Debug and NDEBUG Release. CTest timeouts are 30 seconds. Every public header is compiled as the first include in an independent target with propagated dependencies.

Warnings: GCC/Clang Wall, Wextra, Wpedantic, Wconversion, Wsign-conversion, Wshadow; opt-in ENGINE_WARNINGS_AS_ERRORS affects authored targets only. Format policy is clang-format 18 with `.clang-format`: `python3 scripts/format.py --check` or `python3 scripts/format.py` to apply. The pinned check passes locally with clang-format 18.1.8; the Phase 00 log is in `.agents/evidence/p00/format-check.log`. CI runs the same gate.

CI specifies Linux Debug/Release/ASan+UBSan, a separate bounded Xvfb smoke, negative-runner checks, five CPU benchmark runs, package/source checks and artifact upload. It has not executed remotely: the GitHub Actions runs recorded on 2026-11-15, including the Phase 00 PR, all failed to start because of repository billing, so local Phase 00 logs are the current evidence. CI dependency installation occurs only on disposable GitHub runners. Virtual graphics is not physical GPU/controller coverage. Failures and unavailable graphics infrastructure must stay visible.

## Consumers and source package

`tests/consumer` supports `-DENGINE_SOURCE=<absolute source root>` for add_subdirectory and otherwise uses find_package(GameEngine). Configure an ordinary Release build, install with `cmake --install <build> --prefix <stage>`, relocate the stage, then set the relocated path in the consumer's CMAKE_PREFIX_PATH alongside its dependency prefix. Build and run `consumer`; no engine source path is allowed in exported usage requirements. Tests are excluded from installed headers.

`python3 scripts/source_archive.py` creates `build/GameEngine-0.1.0-source.tar.gz` from explicit authored roots, including authored files regardless of Git tracking state, excluding .tools/build/.git/audit outputs and local private roots. This is a validation candidate, not an authorized or licensed release. The existing audit evidence is preserved locally. Use the script rather than ad-hoc file lists so removed paths cannot reappear in a candidate.
