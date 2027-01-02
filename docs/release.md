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

## Release Gate A candidate (ENG-P0/P1) — NOT PASSED

Milestone 1 of [the audit roadmap](../.agents/ENGINE_PRODUCTION_READINESS_AUDIT_AND_ROADMAP.md):
the Phase 0–1 stabilization plus ENG-P2-001 (asset generations) and ENG-P3-001
(GL state). It was merged into `main` through #19 (`160d699`) and the Windows
follow-up #20 (`583d039`); the 2026-12-24 audit follow-up #25 (`3cf71ba`) added
Windows packaging and UTF-8 paths, `SyncTransforms`/asset-root correctness
fixes and ENG-P2-003 scene v3 identity. Hosted CI runs the full workflow on
Linux, Windows and Fedora. Automated evidence is in
[`.agents/evidence/eng-p0-p1/`](../.agents/evidence/eng-p0-p1/README.md) and
[`.agents/evidence/audit-followups-2026-12-24/`](../.agents/evidence/audit-followups-2026-12-24/README.md).

**Status: candidate, not passed.** Green runs recorded on 2026-12-23/24:
PR #19 on `c3a9f94` (run `51420131792`), PR #20 on `3f033db` (run
`51425109455`), the `main` push for the #20 merge on `583d039` (run
`51431328720`), PR #25 on `e82e4b3` (run `51542000411`), and two complete runs
on the final candidate `main` commit `3cf71ba`: push run `51545516224` and
`workflow_dispatch` run `51549902221`. Gate items A1–A8, A12 and A15 are met on
that candidate; A9 is met locally and A14 for the source and Linux package.
Owner/hardware items A10, A11's packaged Windows runtime/fresh-machine replay,
A13 and the manual checklist below remain open.

| # | Status | Result on the candidate |
| --- | --- | --- |
| A1 | Met | GCC 13/Clang 18 Debug/Release/ASan+UBSan and MSVC Debug build and test in hosted CI; Fedora 43 builds cleanly without `libstdc++-static` and verifies the packaging probe. Two complete green runs on final candidate `3cf71ba` (push `51545516224`, dispatch `51549902221`). |
| A2 | Met | Hosted Linux Debug/Release/Sanitize, Clang Debug/Sanitize and whole-suite TSan pass with zero sanitizer reports; local GCC 15.3.1 and Clang 21.1.8 evidence is retained. |
| A3 | Met | 2D image tests, GL-state hygiene and render-core tests pass on Mesa llvmpipe under Xvfb in the hosted graphics job. |
| A4 | Met | Physics regression scenes, contact/one-way/tap-height cases and the recorded playthrough are deterministic at 30/60/144/1000 rendered frames/s. |
| A5 | Met | Hosted playthrough/package checks verify zero live GPU objects, assets, voices, entities and allocator backings; the API disallows late GL calls and reports orphaned releases. |
| A6 | Met | Scene round-trip including empty entities, version and malformed-document rejection preserving the scene; the 240-scenario save fault matrix always leaves a readable generation. |
| A7 | Met | Malformed JSON, scene, Tiled, binding, save, image and audio corpora run under hosted ASan/UBSan with logged errors, no crash and no changed live state. |
| A8 | Met | Recorded keyboard input completes both 2D levels deterministically; replay format `simulation 2` and focus pauses are covered by hosted tests. |
| A9 | Met locally | 30-minute simulated soak: 34 playthroughs and the recorded hash every loop; 30-minute real-time packaged run completed 107,515 frames and 34 playthroughs on Mesa llvmpipe. |
| A10 | **Not met** | Reference machines are named in ADR 0012: the maintainer's Fedora 43 laptop and Windows 11 x64 machine. The frame-time measurements on both are outstanding (ENG-P9-001). |
| A11 | **Partly met** | The static-runtime Linux package verifies from a fresh directory and is byte-reproducible with `MANIFEST.sha256`. Windows packages bundle `glfw3.dll` and `stb_vorbis.txt`, isolate `APPDATA`/`LOCALAPPDATA` during `--verify`, and are structurally verified in the hosted Windows job (downloaded package artifact under `.agents/evidence/audit-followups-2026-12-24/`); a packaged Windows run on a Windows OpenGL host and a fresh-machine replay remain. macOS is unsupported (ADR 0012). |
| A12 | Met | The forced-assertion death test logs file:line and aborts in hosted CI. |
| A13 | **Not met** | Docs are updated; execution by someone other than the author is outstanding. |
| A14 | Met for source and Linux package | MIT licence and notices remain; re-run the full-history secret scan before any tag. |
| A15 | Met | F01–F12, F06b and F17's archive half are fixed with regression tests; the CI gates record head SHA/test counts and fail cleanly, and two complete hosted runs on final candidate `3cf71ba` (`51545516224`, `51549902221`) passed on Linux, Windows and Fedora. |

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
- **Not met at the time:** hosted CI was unavailable during the original
  draft; it now runs (the stack is superseded by the merged 3D work). Windows and
  macOS packages, the named reference-machine frame-time budget (Q9), an
  independent tutorial execution, physical controller/audible checks and owner
  review remain open.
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
  Windows packages, independent tutorial execution, physical controller/audible
  checks and owner review (B9). Hosted CI now runs the stack's tests.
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

## SDK relocation qualification update (2026-12-31)

Main `bb8aeafc79a6afe29d9000d993588743d8a6a38b` (#30) adds the desktop-free
Simulation SDK. [Foundation run 52358352945](https://github.com/NovrusShehaj/2D-3D-GameEngine/actions/runs/52358352945)
succeeded on that exact commit for Linux/Clang/TSan/MSVC, graphics/software-Mesa,
Fedora and the slice workflows. Optional two-hour soak and designated graphics
were skipped, not passed. This does not close hardware/manual release gates.

A follow-up caught a concrete installed-package defect: an unqualified
`find_package(GameEngine 0.1 REQUIRED)` succeeded on a simulation-only install
without a `GameEngine::Engine` target. It now fails at configure with the
correct component/install guidance. The new relocation contract requires
the source and installed binaries/headers to stay at their intended relocated
paths, tests a Simulation consumer in both SDK variants with desktop dependency
discovery disabled, and tests default and explicit Engine rejection from
a simulation-only SDK. A full desktop SDK consumer exercises linked subsystems.

Local evidence: macOS 27.2.1 arm64 / Apple Clang 21 / CMake 4.4.3,
**headless only**: native Debug, Release and ASan+UBSan configurations each
passed the source simulation and independently generated, installed/relocated
consumer (six CTest passes total). Both invalid desktop requests were rejected
at configure in every profile (six negative controls); regenerated original
main config reproduced the unqualified false-success. The desktop engine on
macOS remains unsupported. Hosted native Windows/Ubuntu full-SDK verification
on the new PR is pending, not implied by these headless-only tests.

The closed #23/#24 branch intent was checked against the current code
([integration record](integration.md)); no stale branch is merged. Gate A/B/C
remain **NOT PASSED**: true clean-machine packaged Windows gameplay/replay,
manual resize/DPI/focus/fullscreen and physical controller/audio/GPU/pacing,
reference frame-time/VRAM measurements, independent tutorials, and the
Gate C workload/owner/release approvals still need evidence. No installation
or release is authorized by a successful SDK consumer contract.

## Unresolved release gates

- **Licence:** selected as MIT (see [LICENSE](../LICENSE)). Keep `LICENSE`,
  `THIRD_PARTY.md`, and the dependency notices in every source and binary
  distribution. The owner still owns the final distribution review.
- **CI:** the workflow runs on hosted GitHub Actions (Linux Debug/Release/
  Sanitize, Clang, Windows MSVC, Fedora 43, graphics, platformer, 3D slice,
  P23-P25 sandbox, DevUI, TSan, 3D sanitize and format; the two-hour soak and
  optional designated-GPU job remain opt-in). Runs `51420131792` (PR #19),
  `51425109455` (PR #20), `51431328720` (`main` push after #20) and
  `51542000411` (PR #25) were green on 2026-12-23/24, followed by two complete
  green runs on candidate `3cf71ba`: `51545516224` (push) and `51549902221`
  (`workflow_dispatch`), recorded in
  [`.agents/evidence/audit-followups-2026-12-24/`](../.agents/evidence/audit-followups-2026-12-24/README.md).
  The Windows job also builds a Release `Scene3D` package and verifies its
  layout, manifest, notices and bundled `glfw3.dll`; a packaged Windows runtime
  run and fresh-machine replay remain manual. Each job publishes configuration,
  head/checkout SHA and real test counts and fails on missing reports, failed
  or skipped required tests and sanitizer logs
  ([CI gates](development.md#ci-gates)).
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
The draft stack has since been merged into `main` (see [the integration record](integration.md));
review/merge of this phase and its remaining cross-OS/performance gates are tracked in the
audit roadmap. No release tag/version is published.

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

Local automated evidence and a sample recording accompany the merged stack.
They do not pass Gate A, substitute for supported-OS/physical audio checks, or
complete the owner review; no tag is created.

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
until prerequisite gates and owner review pass; hosted CI is active.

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
  the UHD 620); P24 per-feature budgets are proposals (ADR 0011); a verified
  Windows package and owner review. Hosted CI is active.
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

## Independent rebuild and package parity evidence (ENG-P9-003)

`package_sample.py` now emits `PACKAGE-BOM.json`, a deterministic delivered-file
inventory (byte count and SHA-256, not a dependency-version SBOM), and includes
it in `MANIFEST.sha256`. Structure verification compares the complete actual
file inventory rather than only checking entries listed in the manifest. The
native Windows replay clears `ENGINE_ASSET_ROOT`, uses temporary APPDATA,
LOCALAPPDATA and USERPROFILE, starts in a foreign working directory, and removes
development DLL paths. A no-display skip is exit 77, not a successful replay.

To build the same committed sources twice in independent absolute source and
build paths and compare relocated Simulation SDK inventories:

```sh
python3 scripts/check_release_parity.py --work ../sdk-parity-evidence
```

For a desktop candidate, use the native platform toolchain/dependencies
already described in [development.md](development.md), and run e.g.:

```sh
python3 scripts/check_release_parity.py --sample platformer --work ../sample-parity-evidence
```

Pass `--replay` to require actual native packaged replay on the current
machine. On Windows, use the existing Visual Studio/vcpkg configuration, e.g.
`--generator "Visual Studio 17 2022" --architecture x64` and
`--cmake-arg=-DCMAKE_TOOLCHAIN_FILE=<vcpkg-toolchain-file>` as appropriate. The
script makes both independent Release builds, installs/relocates each SDK,
compiles and runs outside-source consumers, stages each sample, checks manifests
and notices, and compares archive bytes and per-file SHA-256/size inventories.
It requires a previously nonexistent work directory and records the exact
source commit, two inventories, missing/extra/changed files, and archive
identity in `parity.json`. A mismatch is an actionable nonzero exit, not a
claim that different builds are automatically reproducible. The existing
`--verify-structure` path and replay results remain distinct.

This procedure checks two independent builds on one host. It does **not**
certify cross-machine or cross-toolchain reproducibility, driver performance,
physical audio/controllers, Windows clean-machine runtime, an independently
executed tutorial or release approval. Gate A/B/C and P9-003 remain open pending
those applicable release-candidate checks.
