# Phase 01 evidence — CI activation and toolchain matrix

Date: 2026-11-15 (UTC). Branch: `feat/production-readiness-p01-ci`.
PR: [NovrusShehaj/2D-3D-GameEngine#2](https://github.com/NovrusShehaj/2D-3D-GameEngine/pull/2)
(merged).

## Status

The workflow, Clang matrix, dedicated format job, presets, labels, real-GLFW
lifecycle test, benchmark artifact upload, and local documentation are merged.
**Hosted GitHub Actions execution and branch protection were deferred by
explicit owner instruction**; every job still fails before starting because of
the repository billing/spending-limit blocker (B2). The local GCC/Clang
matrices are the accepted phase evidence, but the hosted acceptance criteria
are **not** met and remain release blockers. See
[ci-blocked.log](ci-blocked.log).

## Scope status

| Scope item | Status |
| --- | --- |
| 1. Resolve Actions billing or choose an alternative (Q2) | **Deferred by owner.** The repository remains private; no hosted runner is available. |
| 2. Get the existing matrix green without weakening checks | Implemented; local equivalents pass, hosted run not executed. |
| 3. Add a Clang job (Debug + Sanitize) | Merged; both local configurations pass with `-Werror` and zero warnings. |
| 4. One dedicated format job; document clang-format 18 acquisition | Merged; local format gate exits 0. apt, pip, uv, and container instructions are in `docs/development.md`. |
| 5. Release and CI test presets; `unit` and `graphics` labels | Merged and exercised locally; `engine-assertion-failure` is also labelled `unit`. |
| 6. Real-GLFW lifecycle test under Xvfb, labelled `graphics` | Merged; 100 real Application/window/context cycles pass locally. Headless execution returns 77 and CTest records a skip. |
| 7. Upload benchmark CSVs as artifacts | `foundation-benchmark-csv` upload is merged; five local CSV runs are retained. Hosted upload not executed. |
| 8. Branch protection with required checks and review (Q8) | **Deferred by owner**; required checks are not configured while hosted CI is inactive. The self-review substitute is documented. |

## Local verification

| Check | Result | Log |
| --- | --- | --- |
| GCC Debug/Release/Sanitize unit CTest | pass; 68 cases + assertion-death wrapper (2 tests) in each | `debug-unit-ctest.log`, `release-unit-ctest.log`, `sanitize-unit-ctest.log` |
| GCC Debug/Release/Sanitize graphics | pass; 100-cycle lifecycle test in each | `*-graphics-ctest.log` |
| Clang Debug/Sanitize unit and graphics | pass; zero warnings; 68 cases + assertion wrapper + lifecycle test | `clang-*.log` |
| Headless graphics behavior | CTest skip; direct binary exits 77 | `headless-graphics-skip.log`, `headless-graphics-direct.log` |
| Negative runner controls | `--intentional-failure` exit 1; `--filter=nonexistent-test` exit 3 | `negative-*.log` |
| Five Release benchmark runs | exit 0, 44 CPU summaries each (no null lifecycle) | `benchmark-*.csv`, `benchmark-run-*.err` |
| Installed-header seam check | 10 headers, no test symbols | `installed-header-check.log`, `installed-headers.log` |
| Relocated installed-package consumer | exit 0 | `install.log`, `consumer-*.log` |
| Source archive build/test | pass under the `unit` label; includes the lifecycle test | `source-archive-*.log` |
| Format gate with clang-format 18.1.8 | exit 0 | `format-check.log` |
| Workflow lint / YAML / presets | actionlint 0; YAML/JSON parse; presets listed | `actionlint.log`, `workflow-yaml-parse.log`, `presets-json-parse.log`, `*-presets.log` |

Environment: see [environment.log](environment.log). GCC 16.2.1, Clang
23.1.3, CMake 4.5.0, GLFW 3.4.0, GLM 1.0.1, clang-format 18.1.8. The dependency
prefix is temporary (`/tmp/opencode/p00-deps/prefix`) and is not part of the
repository.

## Deferred work when Q2 is resolved

1. Re-run the PR; make every job green on the head commit.
2. Create throwaway negative-control branches/PRs: one with an intentionally
   failing test (linux job red) and one with a misformatted C++ file (format
   job red). Record and link the run URLs.
3. Download the `foundation-benchmark-csv` artifact and record the evidence.
4. Configure branch protection on `main` with the required checks and the
   documented single-maintainer review substitute.
5. Mark CI-001, TEST-001, PERF-001's CI-artifact criterion, and QUAL-001
   complete, and update the release/README CI statements.
