# Phase 05 evidence — platform abstraction and portability

Date: 2026-11-15/16 (UTC). Branch:
`feat/production-readiness-p05-platform`. PR:
[NovrusShehaj/2D-3D-GameEngine#6](https://github.com/NovrusShehaj/2D-3D-GameEngine/pull/6),
merged as `234fcb3`.

## Status: PARTIALLY COMPLETE

The platform abstraction, engine input enums, window-event queue, vendored GL
loader, debug/forward-compatible context hints, generator-neutral presets, and
Windows/macOS CI job definitions are implemented and **Linux-verified**.

Phase 05 is **not 100% complete**. Its acceptance requires green Windows and
macOS CI plus a manual checklist on each OS. Those did not execute:

- GitHub Actions fail before any job starts because of the repository's billing
  block (see `ci-status.log`). The Windows and macOS jobs are defined in
  `.github/workflows/ci.yml` but have never run (`ci-jobs.log`). The first PR
  run also reported `macos-14` as an unsupported configuration (that image was
  retired on 2026-11-02); the job now uses the supported `macos-15` label, and
  the next run still failed on billing before job start.
- No Windows or macOS host, cross-toolchain, or runner is available locally.
- Xvfb is not installed, so the CI `graphics` job could not be reproduced
  locally; the real-display lifecycle test and Sandbox smoke did run.
- The per-OS manual checklist is unexecuted (`manual-checklist.md`).

Consequently PLAT-001, API-001, and BUILD-001 remain **PARTIALLY COMPLETE**;
D8/D9 are code-fixed but verification-pending; contradiction C1 remains open.
The T0 `0.2.0` tag remains blocked.

## Scope delivered

- `Engine::Window` / `WindowConfig` / `WindowEvent` owns the native window, GL
  context, event queue, content scale, poll/wait/swap, and close state.
- GLFW and glad/GL headers are confined to implementation sources
  (`src/Engine/Platform/Window.cpp` and the input implementation files). No
  platform or graphics header appears in `include/`.
- Engine input enums: `Key`, `MouseButton`, `GamepadButton`, `GamepadAxis`,
  `KeyAction`, `CursorMode`; `SetKeyState`/`SetButtonState` and query methods
  accept them, with one-release integer compatibility overloads.
- Engine `Vec2` replaces GLM in the public mouse API; GLM was removed from the
  build and package config.
- Window events: resize, framebuffer resize, focus gained/lost, close requested,
  and content scale. `Application` drains them and delivers them through
  `OnWindowEvent()`; focus loss resets input synchronously.
- Vendored glad 2.0.8 for GL 3.3 core plus `GL_KHR_debug`, initialized after
  context creation. Forward-compatible and diagnostic/debug context hints;
  debug messages route to `Core/Log`.
- Base CMake presets are generator/compiler-neutral; Windows (MSVC) and macOS
  (AppleClang) jobs run the `unit` label.

## Local verification

| Check | Result | Log |
| --- | --- | --- |
| Fresh preset configure/build/test, all five presets | pass; default `Unix Makefiles` with no generator pin | `preset-*-configure.log`, `preset-*-build.log`, `preset-*-ctest.log` |
| GCC Debug/Release/Sanitize full CTest | pass; 74/74 cases, lifecycle, assertion death | `final-debug-ctest.log`, `final-release-ctest.log`, `final-sanitize-ctest.log` |
| Clang Debug/Sanitize full CTest | pass; 74/74 cases, zero warnings | `final-clang-debug-ctest.log`, `final-clang-sanitize-ctest.log` |
| Post-merge `main` re-run, all five presets | pass; 3/3 CTest registrations each | `main-*-ctest.log`, `main-format.log`, `main-actionlint.log` |
| Negative runner controls | `--intentional-failure` exit 1; `--filter=nonexistent-test` exit 3 | `negative-*.log` |
| Public headers with only `-Iinclude` | pass; 13/13, no platform/graphics include path | `public-header-check.log` |
| Public API platform grep | empty | `public-api-grep.log` |
| Installed-header seam check | 13 headers, no test-only symbols | `installed-header-check.log`, `installed-headers.log` |
| Installed-header platform grep | empty | `installed-platform-leak.log` |
| Relocated consumer | exit 0; package exports no GLM | `install.log`, `consumer-*.log`, `export-glm-check.log` |
| Source archive | builds and passes the `unit` label; contains `third_party/glad` | `source-archive-*.log`, `source-archive-inventory.log`, `source-archive-sha256.log` |
| Five Release benchmarks | exit 0; 44 CPU summaries each | `benchmark-*.csv`, `benchmark-run-*.err` |
| Headless contextless lifecycle (`FoundationBench --null-lifecycle`) | exit 0; null GLFW platform; 0 live backings after teardown | `benchmark-null-lifecycle.log` |
| Real-display Sandbox, 5 frames, vsync | exit 0; ~1.65 FPS (compositor-throttled) | `sandbox-5-frames-vsync.log` |
| Real-display Sandbox, 120 frames, vsync disabled | exit 0; 912 FPS | `sandbox-120-frames.log` |
| Headless graphics skip path | exit 77 with no display | `graphics-headless-skip.log` |
| Format / actionlint / YAML+JSON / diff check | pass | `format-check.log`, `actionlint.log`, `static-parse.log`, `git-diff-check.log` |

Environment: GCC 16.2.1, Clang 23.1.3, CMake 4.5.0, GLFW 3.4.0,
clang-format 18.1.8, Linux 7.2.15. The dependency prefix is temporary and not
part of the repository. See `environment.log`.

## Acceptance

| Criterion | Result |
| --- | --- |
| Public headers compile with no GLFW include path | **pass**: 13/13 with only `-Iinclude` |
| `grep -r "GLFW" include/` empty | **pass** |
| All existing tests pass on three OSes | **not met**: 74/74 pass on Linux only; Windows/macOS jobs never executed |
| Xvfb smoke still passes | **not run locally**: Xvfb unavailable; real-display lifecycle and smoke pass; CI job defined |
| Manual resize/minimize/fullscreen/high-DPI/focus/controller checklist per OS | **not met**: not executed (`manual-checklist.md`) |
| Three-OS CI green | **not met**: hosted Actions blocked by billing before job start |
| PLAT-001 / API-001 / BUILD-001 complete | **not met**: partial until cross-platform and manual verification |
| D8 / D9 closed | **not met**: code fixes are in place; verification is pending |
| C1 resolved | **not met**: remains open |

The local evidence proves the Linux implementation and the API/loader/event
changes. It does not substitute for the Windows/macOS compile, unit, and manual
checks that Phase 05 requires.
