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

## Release Gate B candidate (P18–P19) — NOT PASSED

The 3D vertical slice and developer tools exist and pass their local automated
checks, but Gate B is not passed. Status per item is in the roadmap's Release
Gate B record (§12.2) with evidence in `.agents/evidence/p18-p19/`. Summary:

- **Met locally (Linux x86_64, GCC and Clang, eight configurations):** 3D image,
  physics and animation tests; malformed glTF corpora under ASan/UBSan; the
  scripted key-script traversal and replays at 30/60/144/1000 FPS with one
  hash per host build; 30-minute simulated and real-time soaks without resource
  growth or leaks; the inspector edits and saves the slice's level; Release
  builds and packages contain no ImGui code; Linux package runs from a fresh
  directory.
- **Not met:** Gate A (B1); a named reference machine and the 16.6 ms p99
  budget (B7; the local Intel UHD 620 measures about 30 ms p99, GPU-bound);
  Windows/macOS packages, hosted CI, independent tutorial execution, physical
  controller/audible checks and review/merge (B9).
- **Version and tag:** none.

### Lantern Yard release notes (candidate)

- One walled courtyard: three lanterns (open ground, a platform up a flight of
  steps, behind a gate opened by pushing a crate onto a pressure plate) and an
  exit; title, pause and victory screens; HUD with objective and timer.
- Third-person camera turned with Q/E or the right stick; run, jump; keyboard
  and gamepad. Progress is saved at each lantern and gate (atomic, checksummed)
  and from the pause menu.
- Developer builds (`-DENGINE_BUILD_DEVUI=ON`) add the F1 overlay: performance,
  log, level inspector with hot reload, collider drawing and pause/step.
- Known limitations: one level; bindings are not rebindable in-game (the
  `ActionMap` supports it; the slice has no controls screen); blockout
  geometry and a six-joint humanoid; content generated by script; the demo
  recording comes from a scripted autopilot; frame time on integrated GPUs is
  above 16.6 ms at high resolutions.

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

## P14–P15 compatibility and outstanding gates

The combined 3D branch adds a GL 3.3 forward rendering path and keeps existing
2D data/APIs supported. Scene serialization writes v2 only for 3D/hierarchy
components; v1 2D content/output remains supported. Readers that support only
v1 must reject v2 rather than discard its 3D data. cgltf is statically included
in Engine; consumers have no additional package dependency or public decoder
header. Runtime GPU objects require the owning context/thread through teardown.

Usage/limits: [3D rendering](render3d.md), [ADR 0004](adr/0004-render3d.md).
Local GCC/Clang, sanitizer, import/image and resource checks do not pass Gate A
or certify Windows/macOS/hosted drivers. P12–P13 remains in progress; P14–P15
was implemented at the owner's explicit request on top of that snapshot.
The main-based draft PR identifies its unmerged ancestry and provides a scoped
comparison; retarget/rebase after the prerequisites are resolved. Review/merge and supported-OS
hosted execution remain release gates. No release tag/version is published.

## P16–P17 compatibility and outstanding gates

Jolt 5.6.0 is a new private static dependency, pinned by commit/archive hash.
Initial configuration needs network or the documented verified source override.
The installed package exports/includes libJolt and its MIT notice; consumers do
not include Jolt headers or add a separate Jolt package lookup. Public engine
headers remain platform/GL/Jolt independent. Existing 2D animation and Play
audio APIs remain available; SkeletalStateMachine and PlaySpatial are additive.

ModelData/Vertex now include skins, weights and animation clips. Rebuild binary
consumers because this changes C++ layouts; no stable binary ABI is promised
in 0.x. Scene JSON stays v1/v2 as before. Physics bodies/animation state are not
automatically serialized. All physics control runs on one thread, Step joins
Jolt's jobs, and rendering uses read-only interpolation. GPU teardown precedes
context destruction. Limits and examples: [physics/animation](physics-animation3d.md),
[ADR 0005](adr/0005-physics-animation3d.md).

Local automated evidence and a sample recording accompany the combined branch.
They do not pass Gate A, approve the unmerged P14 dependency, substitute for
supported-OS/physical audio checks, or complete review/merge. No tag is created.

## P20–P22 implementation candidate — release gates remain open

The owner approved Lua and the combined P20–P22 branch ahead of unresolved Gate B.
These phases add jobs/async loading, optional sandboxed gameplay and a real
streamed-terrain renderer with offline cooking, LOD/HLOD, collision and origin
rebasing. Contracts and exact workload commands are in
[jobs, scripting and streaming](jobs-scripting-streaming.md); local raw evidence
and current verification/delivery status are in `.agents/evidence/p20-p22/` and the
roadmap's phase execution records.

The owner named this workstation, 128 MiB of streamed nominal CPU/GPU asset
payloads, and 2 ms/frame of main-thread streaming work for this workload. This
decision does not pass Gate A/B frame-time or supported-platform checks. Timing
admission cannot preempt GL calls; actual overruns are always exposed. Do not
interpret a logical payload ceiling as total process RSS or a universal frame
latency guarantee. Upstream Lua numeric NaN/negative-zero limitations and the
Jolt completion backport are recorded in THIRD_PARTY.md. No release tag is made
until prerequisite gates, hosted CI and review/merge pass.

## Release Gate C candidate (P23–P25) — NOT PASSED

The owner requested P23–P25 on one combined branch
(`feat/production-readiness-p23-p25-sandbox-gate-c`, stacked on the P20–P22
branch). It adds vehicles, navigation, behaviour trees, traffic/crowd LOD, foot
IK, clustered lighting/SSAO/SSR/probes/fog/weather/occlusion culling,
environmental audio and the `OpenWorld` sandbox ([guide](sandbox.md), ADRs
[0010](adr/0010-vehicles-navigation-ai.md)/[0011](adr/0011-advanced-rendering-and-audio.md)).
Status per Gate C item is in the roadmap's Gate C record (§12.3); raw evidence
is in `.agents/evidence/p23-p25/`. Summary:

- **Met locally (Linux x86_64, this workstation):** vehicle regression scenes
  (C4); path, crowd and traffic correctness tests (C5, first half); strict
  real-GL walking-and-driving runs across the 4.1 km world within 128 MiB and
  2 ms/frame of streaming work (C2, for the agreed P20/P22 limits: one lap at
  the matrix snapshot, three laps at the final head); whole-suite TSan 38/38
  (C3); a five-lap two-hour soak with flat resources and heap (C6; RSS grows
  about 1 MB per lap through allocator retention).
- **Not met:** Gates A and B (C1); an agreed agent count/target frame time and
  full-game budgets (C5, C7 — the sandbox is GPU-bound at about 22 ms p99 on
  the UHD 620); P24 per-feature budgets are proposals (ADR 0011); Windows/macOS,
  hosted CI (billing) and review/merge.
- **Version and tag:** none.

### OpenWorld release notes (candidate)

- 4.1 km streamed world of 32 m cells: rolling terrain, a 256 m town with 32
  buildings, sidewalks, plaza and 138 street lamps, east–west and north–south
  highways, trees; day/night (24 min/day) and alternating rain.
- On foot (walk/run/jump, foot IK) or in the car (enter/exit at the driver
  door); 36 traffic cars and 60 pedestrians with level of detail; engine,
  ambience, rain and footstep audio with reverb and occlusion.
- `--demo` autopilot, `--verify-budgets`, `--check-resources`, `--perf-csv`;
  packaged with `scripts/package_sample.py --sample openworld`.
- Known limitations: box-built engine-authored content; pedestrians and the
  player's car do not collide (pedestrians flee); kinematic traffic proxies; no
  traffic lights; scripted autopilot; on Linux it disables Mesa's threaded GL
  dispatch by default (`mesa_glthread`); GPU-bound on integrated graphics.
