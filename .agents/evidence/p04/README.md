# Phase 04 evidence — fixed-timestep loop and frame pacing

Date: 2026-11-15 (UTC). Branch: `feat/production-readiness-p04-frame-loop`.
PR: [NovrusShehaj/2D-3D-GameEngine#5](https://github.com/NovrusShehaj/2D-3D-GameEngine/pull/5)
(merged).

## Status

Implementation and local verification are complete. D3, D11, and TIME-001 are
closed. **GitHub Actions remain deferred by the owner's CI waiver**; the local
GCC/Clang and ASan+UBSan matrices are the accepted phase evidence under the
documented-alternative clause. No hosted green run is claimed; release gate
§4.5 condition 2 remains open.

## Scope delivered

- Persistent fixed-step accumulator in `Application::FrameLoop`.
- New `virtual void FixedUpdate(float fixedDt)` hook; existing `Update` and
  `Render` signatures are unchanged.
- `Config::fixedUpdateRate` (default 60 Hz) and
  `Config::maxCatchUpSteps` (default 8); excess time is dropped at the cap.
- `GetInterpolationAlpha()` returns the accumulator remainder / fixed step in
  `[0, 1)` for rendering.
- Minimized and unfocused-paused frames call `glfwWaitEventsTimeout(0.1)` and
  reset the clock baseline instead of spinning.
- Optional `Config::frameLimiter` / `frameLimitRate` when vsync is off.
- Constructor validation rejects non-finite/non-positive rates and zero
  catch-up steps.
- Six new application tests: accumulator/alpha, stall cap, paused wait,
  minimized wait, invalid timing config, and limiter path.

## Local verification

| Check | Result | Log |
| --- | --- | --- |
| GCC Debug/Release/Sanitize unit CTest | pass; 74 cases + assertion-death wrapper | `*-unit-ctest.log`, `*-test-cases.log` |
| GCC Debug/Release/Sanitize graphics | pass; 100-cycle lifecycle test | `*-graphics-ctest.log` |
| Clang Debug/Sanitize unit and graphics | pass; zero warnings | `clang-*.log` |
| Headless graphics behavior | CTest skip; direct binary exits 77 | `headless-graphics-skip.log`, `headless-graphics-direct.log` |
| Negative runner controls | `--intentional-failure` exit 1; `--filter=nonexistent-test` exit 3 | `negative-*.log` |
| Installed-header seam check | 10 headers, no test symbols | `installed-header-check.log`, `installed-headers.log` |
| Relocated consumer | exit 0 | `install.log`, `consumer-*.log` |
| Source archive | builds/tests under the `unit` label | `source-archive-*.log` |
| Five Release benchmarks | exit 0, 44 CPU summaries each | `benchmark-*.csv`, `benchmark-run-*.err` |
| Format / actionlint / YAML | exit 0 | `format-check.log`, `actionlint.log`, `workflow-yaml-parse.log` |

Environment: see `environment.log`. GCC 16.2.1, Clang 23.1.3, CMake 4.5.0,
GLFW 3.4.0, GLM 1.0.1, clang-format 18.1.8. The dependency prefix is temporary
and is not part of the repository.

## Acceptance

| Criterion | Result |
| --- | --- |
| Elapsed T yields ⌊T·rate⌋ fixed steps | pass: 50 Hz, 5 × 10 ms → 2 steps |
| 10 s stall yields at most the catch-up cap | pass: 60 Hz, cap 3 → 3 steps |
| Alpha in `[0, 1)` | pass in the accumulator test |
| Minimized state calls the wait function and never spins | pass |
| Paused state calls the wait function and never spins | pass |
| Existing application/input tests unchanged | pass |
| Tests pass in all configurations | local GCC/Clang + ASan+UBSan pass; hosted CI deferred by owner |
| No existing hook contract changes | pass: `FixedUpdate` is additive; `Update`/`Render` unchanged |

The hosted CI criterion is not claimed as green. It is a phase-level owner
waiver, not a released green check, and the release gate remains open.
