# Development and public contracts

## Reproduce this workspace

CMake 4.0.3 lives at `.tools/cmake-4.0.3-linux-x86_64/bin`. `.tools/install` supplies GLFW 3.5.1 built with only the null platform, GLM 1.0.1, Khronos GL core headers, and `lib/libGL.so` linking `/usr/lib64/libGL.so.1`. The local gl.h shim exposes core prototypes with GL_GLEXT_PROTOTYPES, defined in application/sample sources. No dependency was reinstalled during completion. GCC is 15.3.1 on Fedora 43, x86_64.

From repository root, reproduce the manual configuration (replace Debug and build directory for Release/sanitizers):

```sh
.tools/cmake-4.0.3-linux-x86_64/bin/cmake -S . -B build/astra-debug -DCMAKE_PREFIX_PATH="$PWD/.tools/install" -DOPENGL_INCLUDE_DIR="$PWD/.tools/install/include" -DOPENGL_gl_LIBRARY="$PWD/.tools/install/lib/libGL.so" -DCMAKE_BUILD_TYPE=Debug -DENGINE_WARNINGS_AS_ERRORS=ON
.tools/cmake-4.0.3-linux-x86_64/bin/cmake --build build/astra-debug --parallel 2
.tools/cmake-4.0.3-linux-x86_64/bin/ctest --test-dir build/astra-debug --output-on-failure --no-tests=error
```

For README presets, put the local CMake bin on PATH and pass the same three dependency overrides to each configure command. All exact executed arguments, exit codes and logs are in `.cursor/evidence/commands.json`. Sanitizer linking is currently blocked by missing libasan/libubsan runtime files. Suppressing sanitizer errors is not a workaround.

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

Warnings: GCC/Clang Wall, Wextra, Wpedantic, Wconversion, Wsign-conversion, Wshadow; opt-in ENGINE_WARNINGS_AS_ERRORS affects authored targets only. Format policy is clang-format 18 with `.clang-format`: `python3 scripts/format.py --check` or `python3 scripts/format.py` to apply. The tool is absent here, so the gate is BLOCKED; CI enforces it and may need formatting before release. No formatter pass is claimed.

CI specifies Linux Debug/Release/ASan+UBSan, a separate bounded Xvfb smoke, negative-runner checks, five CPU benchmark runs, package/source checks and artifact upload. It has not run remotely. CI dependency installation occurs only on disposable GitHub runners. Virtual graphics is not physical GPU/controller coverage. Failures and unavailable graphics infrastructure must stay visible.

## Consumers and source package

`tests/consumer` supports `-DENGINE_SOURCE=<absolute source root>` for add_subdirectory and otherwise uses find_package(GameEngine). Configure an ordinary Release build, install with `cmake --install <build> --prefix <stage>`, relocate the stage, then set the relocated path in the consumer's CMAKE_PREFIX_PATH alongside its dependency prefix. Build and run `consumer`; no engine source path is allowed in exported usage requirements. Tests are excluded from installed headers.

`python3 scripts/source_archive.py` creates `build/GameEngine-0.1.0-source.tar.gz` from explicit authored roots, including untracked real source files, excluding .tools/build/.git/audit outputs and local private roots. This is a validation candidate, not an authorized or licensed release. The existing audit evidence is preserved locally. Do not use git archive of HEAD to validate uncommitted implementation.
