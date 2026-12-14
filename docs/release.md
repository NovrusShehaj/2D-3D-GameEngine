# 0.1.0 foundation release candidate — NOT READY

Static C++17 source/library distribution is the proposed scope. No release or
publication has been performed. Phase 00 committed the verified baseline to
`main` through PR #1 (merge commit `06d110e`); Phase 02 added the MIT licence
and release-hygiene documents; Phase 03 added logging, assertions, configurable
memory, and the frame arena; Phase 04 added the fixed-timestep loop; Phase 05
added the engine-owned platform window, input enums, event queue, and vendored
GL loader; Phase 06 added the OpenGL 3.3 render device and software-rendered
image tests; Phase 07 added the asset root, typed handle/cache system, and
PNG/JPEG/text/JSON loaders; Phase 08 added sprite batching, camera/virtual
resolution, tilemaps, bitmap text, debug draw, and Tiled JSON import; Phase 09
added the in-house scene/entity model, ordered systems, event bus, scene
manager, and versioned JSON serialization. See `.agents/evidence/p00/`,
`.agents/evidence/p02/`, `.agents/evidence/p03/`, `.agents/evidence/p04/`,
`.agents/evidence/p05/`, `.agents/evidence/p06/`, `.agents/evidence/p07/`,
`.agents/evidence/p08/`, and `.agents/evidence/p09/`.

Verified on Linux x86_64: CPU correctness in Debug, Release and ASan+UBSan
configurations (85 cases plus the assertion-death, real-GLFW lifecycle, and
render/render2d image tests, five CTest registrations, zero sanitizer findings),
target-based builds, all 41 public headers compiling standalone with no
platform/graphics include path, the installed-header seam check, a relocated
package consumer, a source archive built from a clean tree, the pinned
`clang-format` 18 check, and a self-terminating 120-frame textured-quad smoke
against a real OpenGL context. P06 triangle/quad, P07 asset render/fuzz, P08
sprite/camera/text/debug/tilemap/Tiled-reference, and P09 scene
round-trip/version/transition tests pass on Mesa llvmpipe or headless CTest.
Those results are reproducible with the commands in
[development](development.md); raw logs are in the phase evidence directories.

Not verified: any operating system other than Linux, the added Windows CI job
(macOS is unsupported, ADR 0012), the per-OS manual resize/DPI/minimize/fullscreen/focus/controller
checklist, physical GPU/vsync pacing, image/asset tests on hosted CI, IME text
input, remote CI execution, and the final binary-distribution review. Licensing and the history secret scan are
resolved for the source candidate.

## Release Gate A candidate (ENG-P0/P1)

Milestone 1 of [the audit roadmap](../.agents/ENGINE_PRODUCTION_READINESS_AUDIT_AND_ROADMAP.md):
the Phase 0–1 stabilization plus ENG-P2-001 (asset generations) and ENG-P3-001
(GL state), on branch `fix/eng-p0-p1-gate-a-recovery`. Code-complete for the
evidence run at `d320fd6`; the later commits change only packaging
reproducibility, a save read-back bound, and documentation, and were re-checked
as recorded in the evidence README. Evidence:
[`.agents/evidence/eng-p0-p1/`](../.agents/evidence/eng-p0-p1/README.md).

**Status: candidate, not passed.** Every automated Gate A check that can run on
Linux passes on an exact export of the candidate. Gate A is not passed until
every applicable CI job (Linux and Windows; macOS is unsupported, see
[ADR 0012](adr/0012-support-matrix-ci-and-save-compatibility.md)) is green twice
on the candidate SHA, through the local gate while hosted runners are
unavailable, and the owner/human items below are done.

| # | Status | Result on the candidate |
| --- | --- | --- |
| A1 | **Partly met** | GCC 15.3.1 and Clang 21.1.8 Debug/Release/ASan+UBSan build with `-Werror` and pass locally; a clean Fedora 43 container builds and tests without `libstdc++-static`. Hosted CI ran once on `main` (2026-12-10: Linux green; Windows MSVC and macOS AppleClang red at build). Those build errors are fixed here but not yet re-run: the candidate's first hosted run (49332973500, 2026-12-14) was refused before any job started by the Actions billing/spending-limit block (B2). As a stand-in, all ten Linux jobs of the workflow were run locally in containers, twice, on `a65cb35` and pass (Ubuntu 24.04 with GCC 13.3 and Clang 18.1.3, and the Fedora 43 job; [local CI evidence](../.agents/evidence/eng-p0-p1/local-ci/README.md)); Windows and macOS remain unbuilt. |
| A2 | Met locally | 11/11 CTest registrations, each run twice, in every configuration; zero ASan/UBSan/LSan reports (leak detection on, no suppressions); audio tests clean under TSan (Clang runtime; this host lacks GCC's `libtsan`). |
| A3 | Met locally | 2D image tests, GL-state hygiene and render-core tests pass on Mesa llvmpipe under Xvfb. |
| A4 | Met locally | Physics regression scenes, the new contact/one-way/tap-height cases, and the recorded playthrough give identical results at 30/60/144/1000 rendered frames/s. |
| A5 | Met locally | Zero live GPU objects, assets, voices, entities and allocator backings after the playthrough, plus zero GL objects and zero orphaned GL releases after the application is destroyed (real binary and 100 forced-failure lifecycle cycles). |
| A6 | Met locally | Scene round-trip including empty entities, version and malformed-document rejection with the scene unchanged; the 240-scenario save fault matrix always leaves a readable generation. |
| A7 | Met locally | Malformed JSON, scene, Tiled, binding, save, image and audio corpora under ASan/UBSan: logged errors, no crash, no sanitizer report, no live state changed. |
| A8 | Met locally | Recorded keyboard input completes both levels deterministically (hash `97471a34fb57eaac`, replay format `simulation 2`); a live session with a forced focus pause replays to the identical hash. |
| A9 | Met locally | 30-minute simulated soak: 34 playthroughs, stable counters, the recorded hash every loop. 30-minute real-time run of the packaged binary (60 fps, llvmpipe): 107,515 frames, 34 playthroughs, no crash, zero live resources at exit. |
| A10 | **Not met** | Reference machines are named in ADR 0012: the maintainer's Fedora 43 laptop (Linux) and Windows 11 x64 machine. The frame-time measurement on both is outstanding (ENG-P9-001). |
| A11 | **Partly met** | The static-runtime Linux package verifies from a fresh directory and is byte-reproducible (three runs, identical bytes); the Windows package is not built yet; macOS is unsupported (ADR 0012). |
| A12 | Met locally | The forced-assertion death test logs file:line and aborts. |
| A13 | **Not met** | Docs are updated; execution by someone other than the author is outstanding. |
| A14 | Met for source and Linux package | MIT licence and notices unchanged; no secrets in the branch diff. Re-run the full-history scan before any tag. |
| A15 | **Partly met** | The audit's P0/P1 defects F01–F12, F06b and F17's archive half are fixed with regression tests; F15 (green hosted checks) stays open until the hosted runs. |

## Release Gate A candidate (P12–P13) — superseded, NOT PASSED

The 2D vertical slice exists and passes its local automated checks, but Gate A
is not passed. Status per item is in the roadmap's Release Gate A record
(`.agents/production-readiness-master-roadmap.md`, §12.1) with evidence in
`.agents/evidence/p12-p13/`. Summary:

- **Met locally (Linux x86_64, GCC and Clang):** automated tests including
  sanitizers and audio TSan; 2D image tests on Mesa (real GPU and llvmpipe);
  P10 regression scenes; zero live GPU objects, assets, voices, entities, and
  allocator backings after the scripted playthrough; save round-trip, version,
  corruption, and interrupted-write tests; malformed asset corpora; the
  recorded-input playthrough through the fake platform and the real-binary
  replay; a 30-minute simulated soak; forced-fatal diagnostics; packaging that
  runs from a fresh directory on Linux; LICENSE and notices.
- **Not met:** hosted CI (Actions do not start: billing), Windows and macOS
  builds/packages, a named reference machine for the frame-time budget (Q9; only
  local baselines are recorded), the tutorial executed by someone other than the
  author, physical controller and audible checks, and review/merge.
- **Version and tag:** none. The roadmap leaves `1.0.0-2d` vs `0.x` to the owner,
  and tags are created only from `main` after every gate passes.

### Lumen Leap release notes (candidate)

- Two levels (Meadow Path, Brick Heights), 55 ember coins, 11 enemies,
  3 checkpoints, title/controls/pause/level-clear/victory screens.
- Keyboard and gamepad controls, rebindable in-game and saved per user.
- Progress is saved at checkpoints and level ends (atomic writes with backup).
- Known limitations: two levels only; no slopes, moving platforms, or
  rigid-body props in the levels; UI has no text entry; content is generated
  procedurally and authored in Tiled's JSON format but was not edited in the
  Tiled GUI; the bundled demo recording was produced by a scripted autopilot.

## Unresolved release gates

- **Licence:** selected as MIT (see [LICENSE](../LICENSE)). Keep `LICENSE`,
  `THIRD_PARTY.md`, and the dependency notices in every source and binary
  distribution. The owner still owns the final distribution review.
- **CI:** the workflow must pass all jobs on the release commit, twice: hosted,
  or through the local gate (`scripts/ci_local.py`, ADR 0012) while hosted
  runners are unavailable. macOS is unsupported and has no job. Hosted
  Actions ran once (run 48478424241 on `main`, 2026-12-10: Linux jobs green,
  Windows/macOS red at build, fixed on the ENG-P0/P1 candidate), but the
  candidate's first run (49332973500, 2026-12-14) was refused for billing
  before any job started, so the owner must restore Actions billing or choose
  another runner (Q2) before this gate can pass. Each job now
  publishes its configuration, SHA and real test counts and fails on skipped
  required tests or sanitizer logs ([CI gates](development.md#ci-gates)).
- **Hardware:** manually check resize/high DPI, minimize/restore, focus, Unicode
  and controller reconnect on target hardware. Record hardware, driver, context
  and vsync.
- **Pacing:** measure separate vsync-on and vsync-off timing on the same graphics
  runner. Current CPU measurements cannot establish graphics performance.
- **Secret content:** the Phase 02 full-history scan found no secrets; re-run it
  before tagging. A filename check alone is not clearance.

## Licensing

The engine is licensed under the [MIT License](../LICENSE), copyright (c) 2026
Novrus Shehaj. Contributions are accepted under the same MIT terms; see
[CONTRIBUTING](../CONTRIBUTING.md).

Third-party components retain their own licences. The acquisition policy and
inventory are in [THIRD_PARTY](../THIRD_PARTY.md); the copied upstream notices
are in [`docs/dependency-notices/`](dependency-notices/). The source archive
includes the engine licence and attribution file; binary distributors must
retain the notices required by the dependencies they ship.

## Versioning and tagging

The project follows semantic versioning. While in `0.x`, breaking changes are
allowed when the changelog records the change and gives a migration note.
`1.0.0` is declared at Release Gate A at the earliest.

- Release tags use `vMAJOR.MINOR.PATCH`, for example `v0.2.0`.
- Pre-releases use `vMAJOR.MINOR.PATCH-rc.N`, for example `v0.2.0-rc.1`.
- Tags are annotated and created only from `main` after the roadmap's
  release-blocking conditions and the phase acceptance criteria pass. Sign the
  tag when a signing key is available.
- A published tag is never moved or deleted. If a release is wrong, publish a
  new patch release.
- The `CHANGELOG.md` entry is the source of the release notes.
- The planned milestones are: M0 `0.1.0` (P00–P02 merged; CI-protected and
  licensed), M1 `0.2.0` (P03–P05, portable foundation; P05 verification
  pending), M2 `0.3.0` (P06–P08, 2D rendering preview), M3 Gate A `0.5.0` or
  `1.0.0`, then the 3D and advanced milestones in the roadmap.
- No tag is created by Phase 02. The first tag remains blocked by CI activation
  and the hardware gates above.

## Secret-content clearance

The Phase 02 scan used gitleaks 8.30.1 over all commits reachable from all refs
with `--redact`. It scanned the full history reachable from all refs (~4.65 MB)
and found **0 secrets**. The
redacted report and command log are in `.agents/evidence/p02/`; the method and
reproduction command are in [security-scan](security-scan.md). Re-run the scan
before every tag. If a future scan finds a real secret, revoke or rotate it
first; history rewriting requires explicit owner approval.

## Compatibility and package contract

OpenGL 3.3 core is requested; P06 provides primitive rendering and P08 provides
the 2D sprite/tilemap/text pipeline, but no 3D scene/mesh pipeline exists.
Shared-library builds fail configure until an export policy exists.
CMake 3.21 replaces 3.15 to support schema-3 presets. Package compatibility is
`SameMinorVersion` while the project is in `0.x`. See development.md for input,
allocator and hook API breaks. Package config discovers OpenGL and GLFW and
exports `GameEngine::Engine`. GLM was removed in P05 when the mouse API moved
to engine-owned `Vec2`. Source candidates exclude generated outputs,
audit binaries and private local files. Distribute the confirmed engine licence
and dependency notices before publishing.

## Dependency attribution inventory

GLFW uses a zlib/libpng-style licence; the vendored glad loader carries its
generated-code terms and Khronos notices; stb_image is public domain or MIT;
picojson is BSD-2-Clause; font8x8 is public domain; the Khronos OpenGL headers
use MIT. OpenGL is supplied by the system driver. GLM was removed as a build dependency
in P05 when the mouse API moved to engine-owned `Vec2`; its historical notice
remains under `docs/dependency-notices/`. The exact upstream notices are copied
into [`docs/dependency-notices/`](dependency-notices/) and
`third_party/glad/`. These dependency terms do not grant a licence to the
engine. Packaged static dependencies and driver
redistribution require retaining the applicable notices. No dependency binaries
are bundled in the candidate source archive.

## Release checklist

1. Confirm the current roadmap phase acceptance rows and §14.1 definition of
   done; an item with an unverified required subcriterion stays BLOCKED.
2. Rebuild a candidate source archive from a clean tree and confirm it contains
   `LICENSE`, `THIRD_PARTY.md`, `CHANGELOG.md`, `CONTRIBUTING.md`, and the
   dependency notices.
3. Run Debug, Release, and ASan+UBSan with GCC plus Debug and Sanitize with
   Clang; run the `unit` and `graphics` labels under `LIBGL_ALWAYS_SOFTWARE=1`.
   The unit label includes the assertion-death wrapper; the graphics label
   includes the real-GLFW lifecycle test, the triangle/textured-quad and 2D
   sprite/tilemap/text/reference-image tests, the scene serializer/manager
   tests, and the 120-frame Sandbox smoke plus screenshot.
4. Run the relocated installed-package consumer, confirm no absolute source
   path is exported, and run
   `cmake -DINSTALL_PREFIX=<stage> -P cmake/CheckInstalledHeaders.cmake`.
5. Preserve five raw benchmark runs and download the CI benchmark artifact when
   CI is active.
6. Run the format gate, the full-history secret scan, and `git diff --check` on
   a clean tree.
7. Execute the physical hardware checklist and the vsync-on/vsync-off pacing
   measurement.
8. Confirm required CI checks are green on the release commit.
9. Add the changelog entry, create the annotated tag from `main`, and publish
   the release notes. Do not tag while any gate above is unresolved.
