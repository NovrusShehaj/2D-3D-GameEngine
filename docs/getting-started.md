# Getting started

This guide takes you from a fresh clone to running the 2D vertical slice, the
test suite, and a packaged build. Commands are run from the repository root.

## 1. Install the prerequisites

You need CMake 3.21 or newer, a C++17 compiler (GCC 11+, Clang 14+, or MSVC
2022), GLFW 3.3+ development files, and OpenGL headers/libraries. Everything
else (glad, stb_image, picojson, miniaudio, the bitmap font) is vendored.

Debian/Ubuntu:

```sh
sudo apt-get install -y cmake g++ libglfw3-dev libgl1-mesa-dev
```

Fedora:

```sh
sudo dnf install -y cmake gcc-c++ glfw-devel mesa-libGL-devel
```

These packages are enough for every build and test preset. Only the optional
self-contained Linux package (step 4, `package` preset) also needs the static
C++ runtime archive, which Fedora ships separately:

```sh
sudo dnf install -y libstdc++-static   # only for the `package` preset
```

Arch Linux:

```sh
sudo pacman -S --needed cmake gcc glfw mesa
```

If GLFW lives in a non-standard prefix, add `-DCMAKE_PREFIX_PATH=/that/prefix`
to every configure command below. Windows (Visual Studio 2022 with vcpkg `glfw3`)
is supported but not yet verified on a Windows machine; macOS is unsupported for
now ([ADR 0012](adr/0012-support-matrix-ci-and-save-compatibility.md)). See the
[release notes](release.md).

## 2. Build and test

```sh
cmake --preset debug
cmake --build --preset debug --parallel
ctest --test-dir build/debug --output-on-failure --no-tests=error
```

Tests labelled `unit` run headless. Tests labelled `graphics` open a real window
and need a display; without one they exit 77 and CTest records a skip, never a
pass. On a machine without a GPU, `LIBGL_ALWAYS_SOFTWARE=1` uses Mesa's software
renderer (CI runs the graphics tests under Xvfb this way).

Other presets: `release`, `sanitize` (ASan+UBSan), `clang-debug`,
`clang-sanitize`. `ctest --preset ci-debug` runs only the headless tests.

## 3. Play the vertical slice

```sh
./build/debug/Platformer2D
```

**Lumen Leap** is a two-level platformer built only from engine features: Tiled
levels, sprite animation, enemies you can stomp, ember coins, checkpoints that
save your progress, a pause menu, rebindable controls, music, and effects.

| Action | Keyboard | Gamepad |
| --- | --- | --- |
| Move | Arrows or A/D | Left stick or d-pad |
| Jump (hold for higher) | Space, Z, or Up | A |
| Drop through a plank | Down or S | d-pad down / stick down |
| Pause | Escape or P | Start |
| Menu confirm / back | Enter / Escape | A / B |

Useful options (`--help` lists all):

- `--demo` plays the bundled recording of a full run; add `--exit-on-victory`
  to quit at the end.
- `--null-audio` runs without an audio device.
- `--uncapped` or `--fps N` disables vsync (uncapped or limited to N fps).
- `--perf-csv FILE` writes per-frame CPU and frame-interval times.
- `--save-dir DIR` keeps saves and bindings out of your user data directory.

Saves and key bindings live in the per-user data directory
(`~/.local/share/LumenLeap` on Linux). Delete that folder to start fresh.

The [tutorial](tutorial-platformer.md) builds a smaller platformer step by
step; its finished program is `./build/debug/TutorialPlatformer`.

## 4. Package the game

On Linux with GCC or Clang, the `package` preset links the C++ runtime
statically into the game so the folder runs on other distributions:

```sh
cmake --preset package
cmake --build --preset package --parallel
python3 scripts/package_platformer.py --build-dir build/package --verify
```

`ENGINE_STATIC_CXX_RUNTIME=ON` (set by that preset) is checked at configure
time with a test link; if the static archive is missing, configuration stops
and names the package to install (Fedora: `libstdc++-static`). Every other
preset leaves it `OFF` and uses the system C++ runtime, so ordinary builds never
need the archive. To package such a build anyway, say so explicitly:
`python3 scripts/package_platformer.py --build-dir build/release --runtime system`;
the package README then records the minimum `GLIBCXX` version it needs. The
script always checks the executable's real linkage and refuses a mismatch.
On Windows use `--build-dir build/release` (the option does not apply).

This writes `build/package/LumenLeap-<version>-<platform>.tar.gz` (a `.zip` on
Windows) with a SHA-256 file and a per-file manifest. Archives are reproducible:
packaging the same build twice produces identical bytes (fixed timestamps,
owners and modes; `SOURCE_DATE_EPOCH` overrides the timestamp), and
`MANIFEST.sha256` inside the package lists every file's hash. The package is a folder containing the
executable, its `assets/` content, the licence, and third-party notices; the
game reads content from the folder next to the executable, so it runs from any
working directory. `--verify` unpacks the archive into a fresh temporary
directory and plays the bundled demo to victory from an unrelated working
directory, failing on leaked resources, missing files, unresolved libraries, or
development files in the package.

## 5. Use the engine in your own project

Install the library and consume it with `find_package`:

```sh
cmake --install build/release --prefix /path/to/stage
```

```cmake
find_package(GameEngine 0.1 REQUIRED)
target_link_libraries(my_game PRIVATE GameEngine::Engine)
```

Start from the [tutorial](tutorial-platformer.md) and the
[API overview](api-overview.md). Contribution rules, the formatting gate, and
the review process are in [CONTRIBUTING](../CONTRIBUTING.md) and
[development](development.md).
