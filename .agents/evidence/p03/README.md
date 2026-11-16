# Phase 03 evidence — core diagnostics, memory configuration, and API seams

Date: 2026-11-15 (UTC). Branch: `feat/production-readiness-p03-core-diagnostics`.
PR: [NovrusShehaj/2D-3D-GameEngine#4](https://github.com/NovrusShehaj/2D-3D-GameEngine/pull/4)
(merged).

## Status

Implementation and local verification are complete. D6, D7, and D10 are
closed. PR #4 is merged. **GitHub Actions were deferred for this phase by
explicit owner instruction**; the local ASan+UBSan matrix is the accepted
evidence under the roadmap's documented-alternative clause. The hosted
sanitizer criterion is **not** claimed green; P01 remains the owner of hosted
CI activation, and a release still requires a green hosted run.

## Scope delivered

- `Engine::Core/Log`: levels, pluggable sink, default stderr sink, level
  filtering, and a fatal path with a POSIX stack trace where `execinfo.h`
  exists. Logging never throws.
- `ENGINE_ASSERT` (compiled out and not evaluated under `NDEBUG`) and
  `ENGINE_VERIFY` (always evaluated), both routed through the fatal handler.
- Application, GLFW callback, and Memory diagnostics routed through the
  logger; `Log.cpp` is the only engine runtime source that writes to stderr.
- `MemoryConfig` sizes in `Application::Config::memory`; transactional
  initialization with invalid-size rollback.
- Linear allocator used as a per-frame scratch arena, cleared at the start of
  every frame; reset/exhaustion tests.
- Private test seams under `src/Engine/Testing/` compiled only with
  `ENGINE_TESTING`; `InitForTesting` and `s_ActiveInputSystem` removed from
  public headers; backing failures use a test-only hook.
- `FoundationBench` uses the public `Memory::GetLiveBackingCount()` diagnostic
  instead of `../src/...`.
- `cmake/CheckInstalledHeaders.cmake` and an assertion-death CTest wrapper.

## Local verification

| Check | Result | Log |
| --- | --- | --- |
| GCC Debug configure/build/CTest | pass, 68/68 cases + assertion wrapper | `debug-configure.log`, `debug-build.log`, `debug-ctest.log`, `debug-test-cases.log` |
| GCC Release configure/build/CTest | pass, 68/68 + assertion wrapper | `Release-configure.log`, `Release-build.log`, `Release-ctest.log`, `Release-test-cases.log` |
| GCC ASan+UBSan configure/build/CTest | pass, 68/68, zero findings | `Sanitize-configure.log`, `Sanitize-build.log`, `Sanitize-ctest.log`, `Sanitize-test-cases.log` |
| Clang Debug `-Werror` | pass, 68/68 + assertion wrapper, zero warnings | `clang-Debug-*.log` |
| Clang ASan+UBSan `-Werror` | pass, 68/68, zero warnings/findings | `clang-Sanitize-*.log` |
| Installed-header seam check | pass: 10 headers, no test symbols | `installed-header-check.log`, `installed-headers.log`, `installed-forbidden-symbols.log` |
| No direct stderr in engine runtime outside the default sink | pass | `no-direct-stderr.log` |
| Relocated consumer | exit 0 | `consumer-configure.log`, `consumer-build.log`, `consumer-run.log` |
| Source archive | includes new sources/scripts; extracted build/tests pass | `source-archive*.log` |
| Benchmark | exit 0, 45 summaries + lifecycle line; public diagnostic | `benchmark-build.log`, `benchmark-run.log` |
| Format / actionlint / YAML | exit 0 | `format-check.log`, `actionlint.log`, `workflow-yaml-parse.log` |

Environment: see `environment.log`. GCC 16.2.1, Clang 23.1.3, CMake 4.5.0,
GLFW 3.4.0, GLM 1.0.1, clang-format 18.1.8.

## Acceptance

| Criterion | Result |
| --- | --- |
| No direct `std::cerr`/`fprintf` in engine runtime outside the default sink | pass (tests/testing excluded) |
| `grep -r "ForTesting\|backingFailureCountdown" <install-prefix>/include` empty | pass |
| All existing tests still pass | 68/68 in five configurations |
| Sanitizer job green | **local pass**; hosted job deferred by owner for this phase (P01) |
| D6, D7, D10 closed | pass; see roadmap §3.6 |

The hosted sanitizer criterion remains explicitly pending. It is not marked as
a pass because the GitHub Actions jobs never start.

## P01 dependency

P03 depends on P01 in the roadmap. P01 is still a draft because the same
billing blocker prevents any hosted run. The owner instructed that GitHub
Actions be skipped for this phase, so P03 was merged on a branch from `main`
and verified locally. P01 still needs a rebase over P02/P03 and must add the
hosted CI evidence before any release. This waiver is phase-level only; it is
not a released green CI result.
