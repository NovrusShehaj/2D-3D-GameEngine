# Development and public contracts

## Build from a fresh clone

Everything below needs only a C++17 compiler, CMake 3.21+, a formatter, and installed GLFW 3.3+/GLM/OpenGL development packages. No repository-local tool tree is required; configuration never downloads dependencies.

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

## Architecture

Engine owns one main-thread Application, its window, InputSystem and Memory service. Copy/move ownership is forbidden. Callbacks detach before input/window destruction; the window user pointer belongs to Application. Standalone InputSystem borrows a live window and owns its callbacks exclusively. A second InputSystem or Application is rejected. Methods are not synchronized; calling from another thread violates the contract.

`Run`: Initialize → BeginFrame → poll → finalize input → Update → Render/swap → Shutdown. Close during poll skips hooks. Render/swap require a context and positive framebuffer size; minimized frames skip Update too. Unfocused pause is optional and keeps polling; elapsed paused time is discarded. Double clock samples produce nonnegative deltas capped at 0.25 seconds. This is variable-step timing, not deterministic simulation. Shutdown is invoked once only if Initialize completed; the first hook exception is rethrown after unconditional native cleanup. Derived RAII members must clean partially initialized user resources. `GetInputSystem` throws after Run; window becomes null, context availability false, GetTime returns zero.

Keyboard/mouse held state includes the press frame; both edge flags can be true for a tap within one poll. BeginFrame expires edges. Repeat does not create new edges. Focus loss clears held/edge state and disables text. Mouse samples initial cursor and accumulates motion/scroll; cursor mode targets its borrowed owner. Invalid indices return released/zero/false as appropriate. Text is UTF-8, limited to 4096 bytes per frame, never splits a scalar, rejects surrogates and values above U+10FFFF, ignores disabled appends, and exposes overflow/invalid flags. BeginFrame/Clear reset text and flags. Allocation failure drops the whole scalar and sets overflow; it cannot escape the callback.

Gamepad slots retain their object identity until InputSystem destruction. GetGamepad(id) returns null for absent/invalid/failed devices; GetFirstGamepad chooses the lowest available ID. Retained borrows reset buttons/axes on disconnect/failed fetch and remain valid through reconnect. Unsupported joysticks are excluded. Names are refreshed on connection, not every frame.

Linear allocation supports power-of-two alignment by padding the actual backing address; it returns null if size plus padding cannot fit. Zero size returns null, zero capacity is valid. Pool construction requires positive object size, power-of-two alignment no greater than max_align_t, and at least one slot. Stride also aligns free-list pointers. Allocate() uses the configured contract; explicit Allocate(size, alignment) rejects zero/oversized/incompatible requests. Invalid/null/interior/foreign/double frees leave state unchanged. One byte of occupancy metadata per slot makes frees constant time. Neither allocator destroys caller objects. Destroy placement objects before Clear; Clear invalidates every borrow, resets usage and preserves peak. Memory Init is transactional, rejects repeated Init, and Shutdown is idempotent; service getters return null outside its lifetime.

No engine factory is exposed: Sandbox constructs its local derived type directly. API compatibility breaks include optional gamepad pointer lookup, explicit BeginFrame, bounded UTF-8 text, stricter allocations, noncopyable ownership, one-shot Run, and CMake 3.21 minimum.

## Tests and quality

EngineTests links a deterministic fake GLFW/viewport implementation only into the test executable. It does not certify a native driver. Tests cover failure injection through actual allocation sites, platform acquisition errors, hooks, clock/poll ordering, input boundaries, and memory lifecycle. Internal backing allocation counters live in `src/Engine/Memory/Backing.hpp`; tests alone change the failure countdown. AllocationProbe replaces new/delete only in EngineTests. Real Sandbox and FoundationBench link the real GLFW library.

`GraphicsLifecycleTest` is the real-platform counterpart: it constructs and destroys a real Application (window, OpenGL context, input, and Memory service) 100 times. It is labelled `graphics`, and exits 77 when neither `DISPLAY` nor `WAYLAND_DISPLAY` is set so a headless `ctest` records a skip. CI runs it under Xvfb.

Run `EngineTests --list` for cases; `--suite=memory`, `--suite=input`, and `--suite=application` select suites. Unknown/no matching selections fail. `--intentional-failure` must return 1 in Debug and NDEBUG Release. CTest timeouts are 30 seconds for `engine-tests` and 120 seconds for `graphics-window-lifecycle`. Every public header is compiled as the first include in an independent target with propagated dependencies.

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

CI defines four job families:

- `linux (Debug|Release|Sanitize)`: GCC with `ENGINE_WARNINGS_AS_ERRORS=ON`, the unit suite, and the negative runner controls. Release also runs five benchmarks, installs and relocates the package consumer, builds and tests the source archive, and uploads the benchmark CSVs as the `foundation-benchmark-csv` artifact.
- `clang (Debug|Sanitize)`: the same unit suite with Clang and `-Werror`.
- `format`: one dedicated clang-format 18 gate.
- `graphics`: the real-GLFW lifecycle test and the 120-frame Sandbox smoke under Xvfb.

CI runs on every pull request and on pushes to `main`. Activation requires a working Actions billing/plan for this private repository (Q2); the workflow itself does not weaken any P00 check. CI dependency installation occurs only on disposable GitHub runners. Virtual graphics is not physical GPU/controller coverage. Failures and unavailable graphics infrastructure must stay visible.

Once activated, `main` is protected with a pull request requirement, strict required checks for the jobs above, and no force pushes or deletions. This is a single-maintainer project (Q8), so the human-review requirement uses the roadmap's documented substitute: a self-review against the PR checklist with a 24-hour cooling period, recorded in the PR. Add a second reviewer to the rule when one exists.

## Consumers and source package

`tests/consumer` supports `-DENGINE_SOURCE=<absolute source root>` for add_subdirectory and otherwise uses find_package(GameEngine). Configure an ordinary Release build, install with `cmake --install <build> --prefix <stage>`, relocate the stage, then set the relocated path in the consumer's CMAKE_PREFIX_PATH alongside its dependency prefix. Build and run `consumer`; no engine source path is allowed in exported usage requirements. Tests are excluded from installed headers.

`python3 scripts/source_archive.py` creates `build/GameEngine-0.1.0-source.tar.gz` from explicit authored roots, including authored files regardless of Git tracking state, excluding .tools/build/.git/audit outputs and local private roots. This is a validation candidate, not an authorized or licensed release. The existing audit evidence is preserved locally. Use the script rather than ad-hoc file lists so removed paths cannot reappear in a candidate.
