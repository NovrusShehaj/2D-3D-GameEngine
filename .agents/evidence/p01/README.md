# Phase 01 evidence — CI activation and toolchain matrix

Date: 2026-11-15 (UTC). Branch: `feat/production-readiness-p01-ci`.
PR: [NovrusShehaj/2D-3D-GameEngine#2](https://github.com/NovrusShehaj/2D-3D-GameEngine/pull/2)
(draft while CI activation is blocked).

## Status

The workflow, presets, labels, real-GLFW lifecycle test, benchmark artifact
upload, and local documentation are implemented and locally verified. The
real GitHub Actions matrix and branch protection are **pending Q2**: this is
a private repository, and every job still fails before starting because of the
repository billing/spending-limit blocker. See [ci-blocked.log](ci-blocked.log).

## Scope status

| Scope item | Status |
| --- | --- |
| 1. Resolve Actions billing or choose an alternative (Q2) | **Pending owner action.** The owner selected "fix billing / upgrade plan" and keeps the repository private. |
| 2. Get the existing matrix green without weakening checks | Implemented; awaiting a runnable Actions environment. Local equivalents pass. |
| 3. Add a Clang job (Debug + Sanitize) | Implemented in the `clang` matrix; both local configurations pass with `-Werror`. |
| 4. One dedicated format job; document clang-format 18 acquisition | Implemented; local format gate exits 0. apt, pip, uv, and container instructions are in `docs/development.md`. |
| 5. Release and CI test presets; `unit` and `graphics` labels | Implemented and exercised locally. |
| 6. Real-GLFW lifecycle test under Xvfb, labelled `graphics` | Implemented; 100 real Application/window/context cycles pass locally. Headless execution returns 77 and CTest records a skip. |
| 7. Upload benchmark CSVs as artifacts | Implemented as the `foundation-benchmark-csv` artifact in the Release job. |
| 8. Branch protection with required checks and review (Q8) | Pending CI activation; the single-maintainer self-review substitute is documented. |

## Local verification

| Check | Result | Log |
| --- | --- | --- |
| GCC Debug configure/build and unit CTest | pass, 61/61 | `debug-configure.log`, `debug-build.log`, `debug-unit-ctest.log` |
| GCC Release configure/build and unit CTest | pass, 61/61 | `release-configure.log`, `release-build.log`, `release-unit-ctest.log` |
| GCC ASan+UBSan configure/build and unit CTest | pass, 61/61 | `sanitize-configure.log`, `sanitize-build.log`, `sanitize-unit-ctest.log` |
| Clang Debug configure/build and unit CTest | pass, 61/61, zero warnings | `clang-debug-*.log` |
| Clang ASan+UBSan configure/build and unit CTest | pass, 61/61, zero warnings | `clang-sanitize-*.log` |
| Real-GLFW lifecycle test (Debug/Release/Sanitize/Clang) | 100 cycles pass in each configuration | `*-graphics-ctest.log` |
| Headless graphics behavior | CTest skip; direct binary exits 77 | `headless-graphics-skip.log`, `headless-graphics-direct.log` |
| Negative runner controls | `--intentional-failure` exit 1; `--filter=nonexistent-test` exit 3 | `negative-intentional-failure.log`, `negative-nonexistent-filter.log` |
| Five Release benchmark runs | exit 0, 45 summaries + lifecycle line each | `benchmark-*.csv`, `benchmark-run-*.err` |
| Relocated installed-package consumer | exit 0 | `install.log`, `consumer-*.log` |
| Source archive build/test | pass; includes `tests/graphics/WindowLifecycle.cpp` | `source-archive-*.log` |
| Format gate with clang-format 18.1.8 | exit 0 | `format-check.log` |
| Workflow lint | actionlint exit 0 | `actionlint.log` |
| YAML/JSON parse | pass | `workflow-yaml-parse.log`, `presets-json-parse.log` |
| Preset discovery | all configure/build/test presets listed | `configure-presets.log`, `test-presets.log` |

Environment: see [environment.log](environment.log). GCC 16.2.1, Clang
23.1.3, CMake 4.5.0, GLFW 3.4.0, GLM 1.0.1, clang-format 18.1.8. The
dependency prefix is temporary (`/tmp/opencode/p00-deps/prefix`) and is not
part of the repository.

## Pending work once Q2 is resolved

1. Re-run the PR; make every job green on the head commit.
2. Create throwaway negative-control branches/PRs: one with an intentionally
   failing test (linux job red) and one with a misformatted C++ file (format
   job red). Record and link the run URLs.
3. Download the `foundation-benchmark-csv` artifact and record the evidence.
4. Configure branch protection on `main` with the required checks and the
   documented single-maintainer review substitute.
5. Update the roadmap statuses, `docs/release.md`, `docs/performance.md`, and
   the README CI statement; mark CI-001, TEST-001, PERF-001's CI-artifact
   criterion, and QUAL-001 complete.
