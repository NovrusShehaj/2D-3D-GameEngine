# Phase 00 evidence — baseline capture and repository integrity

Date: 2026-11-15 (UTC). Branch: `feat/production-readiness-p00-baseline`.
PR: [NovrusShehaj/2D-3D-GameEngine#1](https://github.com/NovrusShehaj/2D-3D-GameEngine/pull/1) (merged).
All commands ran from the repository root. Build trees and the dependency
prefix live outside the repository under `/tmp/opencode/p00-work/` and
`/tmp/opencode/p00-deps/`; they are not committed.

## Environment

See [environment.log](environment.log). Summary:

| Item | Value |
| --- | --- |
| Host | Linux 7.2.15-1-omarchy x86_64 (Omarchy) |
| Compiler (primary) | GCC 16.2.1 |
| Compiler (warning check) | Clang 23.1.3 |
| CMake | 4.5.0 (installed with `mise`, user-level) |
| GLFW | 3.4.0 (built from source, X11 backend, static) |
| GLM | 1.0.1 (built from source) |
| clang-format | 18.1.8 (PyPI wheel, exposed as `clang-format-18`) |
| Display | `DISPLAY=:0` (X11/XWayland); `WAYLAND_DISPLAY=wayland-1` |

Dependencies were installed without root access: CMake through `mise`,
GLFW and GLM into `/tmp/opencode/p00-deps/prefix`, and clang-format 18 in a
throw-away virtual environment. No system package was modified.

## Acceptance checks

| Check | Result | Log |
| --- | --- | --- |
| Debug configure/build/CTest (`--no-tests=error`) | pass, 1/1 registration | [debug-configure.log](debug-configure.log), [debug-build.log](debug-build.log), [debug-ctest.log](debug-ctest.log) |
| Debug case count | 61 passed, 0 failed | [debug-test-cases.log](debug-test-cases.log) |
| Release configure/build/CTest (`-DNDEBUG` confirmed) | pass, 1/1 registration | [release-configure.log](release-configure.log), [release-build.log](release-build.log), [release-ctest.log](release-ctest.log) |
| Release case count | 61 passed, 0 failed | [release-test-cases.log](release-test-cases.log) |
| ASan+UBSan configure/build/CTest (`--no-tests=error`) | pass, 1/1 registration, zero findings | [sanitize-configure.log](sanitize-configure.log), [sanitize-build.log](sanitize-build.log), [sanitize-ctest.log](sanitize-ctest.log) |
| ASan+UBSan case count | 61 passed, 0 failed | [sanitize-test-cases.log](sanitize-test-cases.log) |
| Clang `-Werror` build + CTest | pass, 1/1 registration | [clang-configure.log](clang-configure.log), [clang-build.log](clang-build.log), [clang-ctest.log](clang-ctest.log) |
| Clang ASan+UBSan build + CTest | pass, 1/1 registration | [clang-sanitize-configure.log](clang-sanitize-configure.log), [clang-sanitize-build.log](clang-sanitize-build.log), [clang-sanitize-ctest.log](clang-sanitize-ctest.log) |
| `EngineTests --intentional-failure` | exit 1 (expected) | [negative-intentional-failure.log](negative-intentional-failure.log) |
| `EngineTests --filter=nonexistent-test` | exit 3 (expected) | [negative-nonexistent-filter.log](negative-nonexistent-filter.log) |
| Install to stage, rename stage, relocated consumer configure/build/run | pass, consumer exit 0 | [install.log](install.log), [installed-headers.log](installed-headers.log), [consumer-configure.log](consumer-configure.log), [consumer-build.log](consumer-build.log), [consumer-run.log](consumer-run.log) |
| Installed public headers | 9 headers, no test-header directory, no absolute source path in export files | [installed-headers.log](installed-headers.log) |
| Source archive build from a clean extracted tree | pass, 1/1 CTest registration | [source-archive.log](source-archive.log), [source-archive-inventory.log](source-archive-inventory.log), [source-archive-configure.log](source-archive-configure.log), [source-archive-build.log](source-archive-build.log), [source-archive-ctest.log](source-archive-ctest.log) |
| Archive SHA-256 | recorded | [source-archive-sha256.log](source-archive-sha256.log) |
| Sandbox 120-frame smoke on a real display/context | exit 0, 120 frames, ~59.4 FPS | [sandbox-120-frames.log](sandbox-120-frames.log) |
| Release benchmark, five runs with null lifecycle | exit 0, 45 summaries + lifecycle line per run | [benchmark-run-1.log](benchmark-run-1.log) through [benchmark-run-5.log](benchmark-run-5.log) |
| Pinned clang-format 18 check | exit 0 | [format-check.log](format-check.log) |
| `git diff --check` | exit 0 | [git-diff-check.log](git-diff-check.log) |
| Removed helper files absent and unreferenced by build/source | pass (empty result outside audit/planning records) | [live-reference-check.log](live-reference-check.log) |

## Notes

- The benchmark figures were recorded on this host and are not directly
  comparable with the historical table in `docs/performance.md`, which is
  explicitly labelled as originating on a different machine.
- The 120-frame sample used the X11/XWayland display at `:0`. It proves a
  real GLFW/OpenGL context path, not resize, high-DPI, fullscreen, controller,
  or vsync-pacing behaviour on other hardware.
- Logs may contain absolute `/tmp/opencode/...` build paths. They are retained
  as command evidence, not as reproducible installation locations.
- The PR's GitHub Actions jobs still fail before any step starts because of the
  pre-existing billing blocker (B2). See [ci-status.log](ci-status.log). P01
  owns CI activation; this PR relies on the local logs above.
