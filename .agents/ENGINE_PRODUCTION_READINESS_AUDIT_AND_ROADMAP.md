# GameEngine production readiness audit and engineering roadmap

**14 December 2026 · [NovrusShehaj/2D-3D-GameEngine](https://github.com/NovrusShehaj/2D-3D-GameEngine) · default snapshot `163304710d8dd42333ab2dcee152388a58dbcdda`**

[1 Verdict](#1-verdict) · [2 Evidence](#2-evidence) · [3 Product](#3-product) · [4 Runtime](#4-runtime) · [5 Branches](#5-branches) · [6 Issues](#6-issues) · [7 Pull requests](#7-pull-requests) · [8 Validation](#8-validation) · [9 Subsystems](#9-subsystems) · [10 Findings](#10-findings) · [11 Scores](#11-scores) · [12 Capabilities](#12-capabilities) · [13 Decisions](#13-decisions) · [14 Target architecture](#14-target-architecture) · [15 Roadmap](#15-roadmap) · [16 Reference games](#16-reference-games) · [17 Quality strategy](#17-quality-strategy) · [18 Delivery](#18-delivery) · [19 Gates](#19-gates) · [20 Effort and priorities](#20-effort-and-priorities) · [21 Evidence index](#21-evidence-index)

> **Milestone 1 status (2026-12-14).** Phase 0–1 plus ENG-P2-001 and ENG-P3-001 are implemented on branch `fix/eng-p0-p1-gate-a-recovery` (code-complete at `d320fd6`). Every §10 probe now reports the fixed value and has a regression test; F01–F12 and F06b are closed in code, F09 is verified on a clean Fedora 43 image, and F15's CI gates are in place. The 2D Gate A candidate record, with local evidence for every configuration, is in [`docs/release.md`](../docs/release.md#release-gate-a-candidate-eng-p0p1) and [`evidence/eng-p0-p1/`](evidence/eng-p0-p1/README.md). Corrections to this snapshot: hosted Actions did run once on `main` after #14 merged (run 48478424241: Linux, Clang, sanitizer, graphics, platformer, TSan and format green; Windows and macOS red at build, fixed in `d320fd6`), but the candidate's first run (49332973500 on PR #19, 2026-12-14) was refused for billing before any job started, so runner capacity is again an owner action (the ten Linux jobs pass twice when run locally in containers); LeakSanitizer works on this host. Still open and outside what code can close: ENG-P0-006's two green hosted runs on the candidate (blocked on Actions billing), Windows/macOS packages, the owner-named reference machine (A10), an independent tutorial run (A13), and physical GPU/audio/controller checks.

> **Audit follow-up (2026-12-24).** #25 (`3cf71ba`) merged the remaining audit follow-ups: Windows packaging (bundled non-system DLLs, `stb_vorbis` notice, `--verify-structure`, hosted Windows package check), UTF-8 filesystem paths in glTF/packed archives/samples, `SyncTransforms` prevalidation, packaged-asset root precedence and ENG-P2-003 scene v3 identity with migration fixtures. Hosted CI runs the full matrix on Linux, Windows and Fedora; two complete green runs on final candidate `3cf71ba` (`51545516224` push, `51549902221` workflow_dispatch) are recorded in [`docs/release.md`](../docs/release.md#release-gate-a-candidate-eng-p0p1) and [`evidence/audit-followups-2026-12-24/`](evidence/audit-followups-2026-12-24/README.md). ENG-P0-006 is closed; A10 reference-machine frame times, A13 independent tutorial execution, the physical GPU/audio/controller/DPI checklist and the packaged Windows runtime/fresh-machine replay remain owner/manual items.

## 1 Verdict

**Foundation incomplete, 2/5 overall.** CMake project 0.1.0, no local release tag. On Fedora 43 x86-64 the static SDK builds, installs and runs a consumer. Its strongest use today is prototyping small offline sprite games with finite maps. A studio could start a game jam or evaluate mechanics now. Do not freeze saves, distribute the SDK as stable, or commit a game schedule to the 3D drafts.

The most consequential result is a repeatable loss of the last readable save after recovery followed by an interrupted save. A one-entity scene can also save and successfully load with **zero** entities. Landing on an ordinary fractional coordinate can break the next movement call. Passing tests on the happy path materially overstate readiness. Start with F01–F08 and a repeatable Gate A candidate.

There are two product baselines. Main ends with Lumen Leap. Five draft PRs together contain a substantial second engine configuration including forward 3D, Jolt, skinned animation, tool UI, jobs, Lua, streamed terrain and an urban demonstration. Preserve those investments. The first draft conflicts with main, hosted checks are red and the later work depends on it. No branch demonstrates the full editable sandboxes or cooperative play. No platform currently qualifies for a production claim.

## 2 Evidence

- Root `/home/ghost/Github/2D-3D-GameEngine`. Clean detached HEAD identical to local `main`, `origin/main` and remote default. Origin `https://github.com/NovrusShehaj/2D-3D-GameEngine.git` is private, authenticated read available. No initial tracked or visible untracked changes. Ignored build products excluded. No applicable AGENTS.md found. Existing master plan and .cursor history retained.
- 963 tracked files at HEAD, 126 commits reachable across refs. Graph, tree and source searches, per-branch three-dot diffs including representative implementation and test hunks, historical ADRs and release records, one-off behavioral probes, isolated clean builds. All 13 distinct branch tips examined, one local branch aliases a remote. All 1/1 issues and 5/5 open PRs examined. All 17 PRs inventoried, 12 merged historical PRs considered for context. Inspection depth varies. This is a risk-based source review, not a statement that every line, binary asset or vendored file has been verified.
- GitHub repository metadata and paginated REST branch/issue/pull lists plus review comments, issue discussion/timeline and per-PR GraphQL metadata. All remote branch SHAs matched local tracking refs. No fetch needed or performed. PR base metadata can lag the current target, notably #12. No merges, check reruns on GitHub or review posts.
- Primary records include [README](../README.md), [contribution rules](../CONTRIBUTING.md), [existing phases](production-readiness-master-roadmap.md), [P12–13 evidence](evidence/p12-p13/README.md), [release policy](../docs/release.md), [third-party inventory](../THIRD_PARTY.md) and `docs/adr/`. Both #11 and #14 merged on Dec 10, twenty seconds apart. The master plan starts at `0b77169` with dirty files and ends at line 1799 still calling #11/#14 unmerged. Git ancestry and current GitHub state supersede those status claims. Its local passes remain historical evidence only. This document proposes a new sequence, not retroactive completion of earlier gates.
- Evidence keys **M** = main above, **D12/13/15/16/17** = exact heads in §5. Unless qualified, paths and lines refer to M, 1-based. **V** implemented and verified here within the stated test, **U** implemented but unverified here, **P** partial/prototype, **Plan** proposed or planned only, **0** missing in inspected runtime, **?** unknown, **N/A** excluded. V never certifies an entire subsystem. All future budgets and tasks are proposals.

## 3 Product

Build a source-compatible, statically linked desktop runtime for independent game repositories. Start with two workflows. A designer edits a finite tile level in Tiled or a small 3D level in Blender, validates and cooks it, then a C++ game loads it by ID. A programmer can iterate with debug overlays, replay a failing tick, install the SDK, and ship from a clean machine. Hybrid means 3D with a 2D HUD or a composited sprite pass, with separate cameras and collision worlds.

|Decision for planning|Initial contract and rationale|
|---|---|
|Foundation / developer preview|Repeatable Linux build, loaded 2D scene and lit 3D mesh, clean lifetime tests and external consumer. Until then label the 2D package experimental.|
|Genre-capable alpha|2D platformer, finite editable tile survival and compact first-person horror slices pass §16 functional scripts. Source APIs may break with notes.|
|Beta / release candidate|Freeze the selected feature set, schemas, support machines and public headers. Complete tools, migration fixtures, release packages, profiling and two independent integrations.|
|Production-ready v1|Require A and B plus §19 on one tagged revision. Include offline 2D, bounded editable tiles, room-scale 3D exploration/horror and HUD hybrids. Stretch tracks are voxel survival, streamed urban driving and 2–4 player co-op. Qualify each separately, including C before an urban claim.|
|Platforms|Propose Fedora 43 reference image plus Ubuntu 24.04 x86-64 GCC 13/15 and Clang 18/21, Windows 11 x64 VS 2022 MSVC 19.4x. C++17, CMake ≥3.21, Ninja or VS, same toolchain/runtime per binary. Retain macOS AppleClang checks as experimental. Existing A includes macOS, so either pass it too or explicitly ratify and publish the narrower contract before claiming a revised gate. No console, mobile or browser promise.|
|Client|One resizable high-DPI GLFW window, windowed/borderless, GL 3.3 core, VAOs, instancing, sRGB textures, depth comparison and renderable RGBA16F for 3D. Probe formats/limits, require functional driver, fallback quality presets. Keyboard, mouse and one standard gamepad, remapping, adjustable sensitivity, subtitles and separate bus gains.|
|Runtime|60 Hz fixed game simulation with bounded catch-up and interpolated presentation. Reproducible same-build action tests. No cross-machine floating-point lockstep guarantee. Null audio and display-free simulation for CI. Optional authoritative host later.|
|Content and distribution|PNG atlas, Tiled JSON subset, glTF 2.0/GLB subset, WAV and approved compressed audio, licensed fonts, versioned scene and save JSON, cooked read-only packs. Static SDK, per-OS game archive and notices. Support saves across 1.x, retain migration fixtures from first public save version. Reject newer formats without writing.|
|Outside v1|General editor suite, arbitrary untrusted mods, dynamic plugin ABI, photoreal renderer, open-ended rigid-body 2D simulation, MMO infrastructure, full-city production, universal gameplay framework. Reconsider only when a game funds the workflow and tests.|

## 4 Runtime

### Observed architecture on M

```mermaid
flowchart TD
  AppGame[Sandbox or Platformer2D] --> App[Application]
  App --> Memory[Memory and diagnostics]
  App --> W[Window and GLFW context]
  App --> I[InputSystem]
  W --> I
  App --> Hooks[Virtual frame hooks]
  Hooks --> Game[Platformer Game]
  Game --> Actions[ActionMap and recording]
  Game --> States[GameStateStack and level]
  States --> Scene[Scene and events]
  States --> Physics[Physics2D and controller]
  States --> Saves[SaveFile]
  Game --> Audio[AudioSystem and miniaudio]
  Game --> Assets[AssetManager]
  Assets --> Loaders[stb and picojson]
  Game --> Draw[Render2D and UI]
  Draw --> RD[RenderDevice and GL resources]
  Assets --> RD
  RD --> W
```

- `CMakeLists.txt:6–45,169–200,212–240,380–437` builds one Engine archive with private loader/decoder objects, public alias `GameEngine::Engine`, tests, samples and optional benchmarks. `include/Engine` is the SDK, `src/Engine` contains implementation, private testing seams and the unit runner. `cmake/` exports the package. `tests/` adds fixtures, integration, render, audio, physics and consumer coverage. `scripts/` handles packaging/format/tutorial checks. No engine-owned global world is required.
- `src/Engine/Core/Application.cpp:25–105,106–218,220–253` validates one owner, initializes memory, window/context and input, then calls Initialize once. Reset scratch, sample/clamp clock, begin input, pump GLFW, update devices, deliver window events. Unfocused/minimized waits discard idle time. ProcessInput runs before zero or more fixed ticks. Capped accumulator drops surplus time. Alpha feeds render after variable Update, then swap and optional sleep. On exceptions the first failure survives shutdown. Shutdown only follows successful initialization, then input and window go away. Derived GL members can live longer than the context (F10).
- `samples/Platformer2D/main.cpp:165–208` forwards hooks. `samples/Platformer2D/PlatformerGame.cpp:1620–1690,1745–1764` binds assets and actions, consumes per-tick input, advances state stack and particles and hashes ticks. Level code owns collision and scene updates. `src/Engine/Gameplay/GameStateStack.cpp:62–136` queues transitions and dispatches layered states. Rendering is game-directed. A component alone does not cause a draw or collision.
- Example path through `src/Engine/Assets/AssetManager.cpp:153–228,240–272,383–435` resolves roots, checks canonical confinement, reads bytes, decodes, registers a typed slot, returns a generation-checked handle. Text goes to JSON/scene or Tiled. Texture creation needs a renderer. Commands borrow textures through SpriteBatch::End and use shared GL buffers, programs and a VAO. Release decrements references, unloading invalidates slots. The manager and context must outlive their users.
- Preserve private backend headers, explicit lifetimes, failure injection, fixed tick hooks, playthrough hashes, null mixing, image fixtures, consumer checks and phase ADRs. These allow incremental repair with useful comparison points.

## 5 Branches

GitHub branch names below drop the common prefix `feat/production-readiness-` except for main. Dates are November 2026 unless marked December. **Δ** is ahead/behind the PR base recorded in the REST list. **MΔ** compares today’s main. Counts include merges and docs. File counts include evidence and third-party bytes. Integrated tips are their own merge bases against M. Confidence high for graph and integration, medium for implementation completeness.

|Tip and date|SHA|PR base · Δ · files|MΔ|Purpose, review evidence and disposition|
|---|---|---|---|---|
|main (local + origin, origin/HEAD) Dec 10|1633047|self · 0/0|0/0|Active default, tree equals #14. Stabilize before stack.|
|p05-platform 15|7c37614|05bebd1 · 7/0 · 106|0/42|#6 integrated, Window callbacks and FakePlatform replace direct usage. Retest process ownership and focus. Archive candidate.|
|p06-render-core 16|9ee66b1|63ebea8 · 5/0 · 75|0/34|#7 integrated, move cleanup in IndexBuffer and GL render checks. Retain tests, fix VAO state on main. Archive candidate.|
|p07-assets 16|9caa097|f33aa87 · 5/0 · 75|0/27|#8 integrated, canonical resolver, AssetTest and render fixtures. Carry generation and parser fixes forward. Archive candidate.|
|p08-render2d 16|7f24a2d|9bd57d9 · 6/0 · 90|0/18|#9 integrated, sorting, Tiled, camera and reference image. Zoom and cross-texture cases missing. Archive candidate.|
|p09-scene 16|f0b0796|e7b1493 · 4/0 · 70|0/12|#10 integrated, sparse pools and SceneTest. Clear and empty entity defects remain. Archive candidate.|
|p10-p11-physics-audio 16|b0e388a|71e9c2f · 4/0 · 69|0/6|#11 integrated, swept Move, miniaudio, physics/audio tests. Fix contact rounding on M. Archive candidate.|
|p12-p13-gameplay-slice 16|780a08e|da235cf · 4/1 · 111|0/2|#14 integrated, fork at b0e388a. Playthrough and saves meaningful, recovery gap. Keep as comparison through #15.|
|p14-p15-render3d-lighting 16|fa2fb03|71e9c2f · 10/0 · 227|5/5|#12 conflicting draft, fork with M at c85deba. Recut rendering delta only.|
|p16-p17-physics-animation 16|660af83|fa2fb03 · 3/0 · 100|8/5|#13 blocked draft, same M fork. Restack physics after import.|
|p18-p19-slice3d-devtools 17|8338164|660af83 · 8/0 · 165|13/2|#15 incomplete draft, M fork 780a08e via 1e8122e. Split tools from Lantern Yard.|
|p20-p22-jobs-scripting-streaming 17|8317d25|8338164 · 5/0 · 205|18/2|#16 blocked draft, M fork 780a08e. Extract safety fixes, isolate optional Lua and streaming.|
|p23-p25-sandbox-gate-c 18|c7b4c9b|8317d25 · 16/0 · 286|34/2|#17 prototype draft, M fork 780a08e. Keep as experiment and separate workloads.|

All listed PR bases except #14 are ancestors of the corresponding head. Earlier #1–5 branches no longer appear in the remote list. No separate release or experiment refs discovered. Integrated means reachable even if acceptance was incomplete. No deletion is proposed without preserving PR history and checking consumers. §21 identifies feature commits and gives full tip hashes.

## 6 Issues

[**#18 Fedora Platformer2D link prerequisite**](https://github.com/NovrusShehaj/2D-3D-GameEngine/issues/18) opened Dec 10, open, bug and documentation, unassigned, no milestone. One comment confirms that installing matching libstdc++-static 15.3.1 restored the clean debug build and all 11 checks. Timeline reports a cross-reference from item #2, not a closing link. No open PR declares a closing issue. Zero closed non-PR issues returned.

**Confirmed documentation omission, conditional failure, High/P0 for onboarding, F09.** `CMakeLists.txt:396–399` requests static GCC runtimes, `docs/getting-started.md:21` and `docs/development.md:16` omit the Fedora archive. This machine already has it. The absent-package failure is reporter evidence. No uninstall attempted. D17 extends exposure to Scene3D (`CMakeLists.txt:642,676`). Document it immediately, then limit the flags to an explicitly checked packaging configuration. Test with and without the archive. Keep separate from driver failures.

Propose new internal tickets for F01–F08, F10–F16 and release evidence, grouped by §15 task. Use private triage for input safety. Historical review comments are regression leads, distinct from issues. None filed here.

## 7 Pull requests

All five are drafts. Each had one automated draft-skip comment, zero submitted reviews, no review decision and zero inline comments among the 40 repository-wide review comments. No closing issue references. **Failures/skips** below are rollup counts, plus one successful GitGuardian status each. The phase logs and PR bodies report hosted Actions being refused for billing. Failed job status is verified, the present billing configuration is unknown. A skipped job and a successful outside check supply no compile evidence. Links use the observed rollups, which sometimes postdate the runs quoted in descriptions.

|PR · created|Head → target (names in §5)|GitHub signal · failures/skips|Verdict|
|---|---|---|---|
|[#12 feat(p14–p15) glTF PBR, shadows, environment lighting and visibility](https://github.com/NovrusShehaj/2D-3D-GameEngine/pull/12) · Nov 16|D12 → main, reported 71e9c2f, live 1633047|CONFLICTING/DIRTY [11/0](https://github.com/NovrusShehaj/2D-3D-GameEngine/actions/runs/43957143918)|Changes required|
|[#13 feat(p16–p17) Jolt physics, spatial audio and GPU skeletal animation](https://github.com/NovrusShehaj/2D-3D-GameEngine/pull/13) · Nov 16|D13 → D12|MERGEABLE/UNSTABLE [11/0](https://github.com/NovrusShehaj/2D-3D-GameEngine/actions/runs/43967995097)|Blocked|
|[#15 P18–P19 Lantern Yard 3D vertical slice and developer tools (Gate B not passed)](https://github.com/NovrusShehaj/2D-3D-GameEngine/pull/15) · Nov 17|D15 → D13|MERGEABLE/UNSTABLE [14/0](https://github.com/NovrusShehaj/2D-3D-GameEngine/actions/runs/44024410017)|Changes required|
|[#16 feat(p20-p22) add bounded jobs, Lua gameplay and streamed terrain](https://github.com/NovrusShehaj/2D-3D-GameEngine/pull/16) · Nov 17|D16 → D15|MERGEABLE/UNSTABLE [14/1](https://github.com/NovrusShehaj/2D-3D-GameEngine/actions/runs/44098118855)|Changes required|
|[#17 P23–P25 vehicles, navigation/AI, advanced rendering/audio, OpenWorld sandbox (Gate C NOT PASSED)](https://github.com/NovrusShehaj/2D-3D-GameEngine/pull/17) · Nov 18|D17 → D16|MERGEABLE/UNSTABLE [15/1](https://github.com/NovrusShehaj/2D-3D-GameEngine/actions/runs/44299112004)|Draft/incomplete|

### D12 — extract the renderer

The recorded 227-file comparison includes #11 and WIP gameplay. The requested delta from c85deba is 133 files. The live three-dot merge base is also c85deba. 25 paths overlap both lines including CI, CMake, gameplay and documentation. A read-only three-way textual inspection shows markers in the master roadmap, README and changelog. It is a lower bound on integration work. The inherited style commit 7e82506 overlaps cd7fd9e. Preserve completed #14 behavior.

Good separation of CPU import and context-bound upload. `src/Engine/Render3D/GltfLoader.cpp:88–110,194` checks strided accessors with subtraction/division before use. `src/Engine/Render3D/Renderer3D.cpp:144,795–852,919–975` restores viewport, instances meshes, handles shadow passes, alpha sorting and delayed timer results. `tests/render3d/ImportTests.cpp:8–20` exercises real math. **Block** on F02/F03/F08 in v2 loading (`src/Engine/Scene/SceneSerializer.cpp:193–209,255`), conflicts, #14 parity, image/driver and install checks. Add rejection fixtures for nonnumeric TRS and invalid hierarchy, mixed 2D/3D state and memory ceilings during embedded texture decoding. Nonblocking improvement: split importer, transforms and lighting review units, publish a material compatibility sheet from ADR 0004. Confidence high on overlap, medium on visual correctness.

### D13 — isolate Jolt and animation

`cmake/JoltDependency.cmake:22–26` pins a reproducible archive. `src/Engine/Physics3D/World.cpp:481–522,588–599` integrates fixed-step Jolt characters and syncs **root-only** transforms. A bad binding later in the vector throws after earlier writes. Reject the batch before mutation or document partial application. `src/Engine/Animation/SkeletalAnimation.cpp:355,456` advances poses and transitions. Physics, spatial audio, animation and image fixtures are stronger than a rotating-model demo. **Block** full acceptance until D12, the Jolt job-completion change in #16 (98932fb), repeated shutdown under TSan, invalid binding and character/platform tests across render rates, palette bounds, shadow parity and installed SDK rebuild. Do not assume upstream 5.6 shipped with the later local patch. Optional follow-up: document local vs world root motion authority and profile crowds with both job pools. Confidence medium, GPU skinning and audible spatial output unverified.

### D15 — split tools and game

Merge 1e8122e already incorporates 780a08e, whose tree equals M. A replay of that merge after restacking risks duplicating gameplay changes. Keep the sample-specific `samples/Scene3D/LanternGame.cpp:817,959–962,1394–1395,1490–1505,1769` character, yaw, resume, glTF and save workflow. Optional ImGui, clock profiling, delayed GPU queries and staged reload are useful. **Block** editor writes until F01–F04 close. `src/Engine/Assets/HotReload.cpp:133–154` parses scratch then reparses into live Scene. A syntactically valid malformed collection can pass both and Clear drops subscriptions and systems. Test active reload with bindings, malformed file, missing dependencies, undo and context shutdown. Keep shipping symbol scan and test DevUI both ways. Separate the profiler from game packaging. Historical GPU p99 about 30 ms on UHD 620 (`docs/release.md:74–86`) misses provisional B7, so defer Gate B even if the code becomes reviewable. Confidence high on reload path, medium on performance portability.

### D16 — extract safety work first

`src/Engine/Assets/PicoJsonImpl.cpp:77–99` guards depth, AssetManager keeps generations, and `src/Engine/Assets/AsyncAssetLoader.cpp:140–158,205–250` retires cancelled tickets and measures owner-thread publication. Preserve these plus the Jolt synchronization patch separately. **Block** general streaming on F13. `src/Engine/World/WorldStreaming.cpp:235–265` directly submits while `src/Engine/Jobs/JobSystem.cpp:79–82` throws on capacity. Sharing with decoders can propagate normal pressure out of Update. Test with a deliberately full queue and verify retry progress, stable resident collision and no leaked reservations. `src/Engine/Scripting/LuaRuntime.cpp:362–380` protects execution, but ADR 0009 lines 31–40 explicitly allow partial host effects. Limit to trusted code, stage writes, review Lua fixes and isolate build flags. Nonblocking improvement: expose queue latency and separate decoded peak from resident bytes. Confidence high on paths, medium on real saturation frequency.

### D17 — retain as optional experiment

`src/Engine/Physics3D/World.cpp:548–686,791` adds suspension, removal and origin shifts. `src/Engine/Navigation/TileStreamer.cpp:71,126` schedules nav tiles. `samples/OpenWorld/SandboxGame.cpp:414–437` aggregates payloads and time. Useful independent tests cover navigation, vehicles, AI, lighting math and traversal. The local Detour grid patch is hash-guarded (`cmake/RecastDependency.cmake:32–48`). **Block** Gate C on F13–F15, inherited safety failures and absent agent/full-frame guarantees. `samples/OpenWorld/main.cpp:341–377,520–523` counts certain wall overruns separately and changes a Mesa default. Work accounting is useful but a player still sees wall time. Compare both driver settings and capture actual intervals. Check invalidation on tile unload, parked-car identity, off-route teleports, save/rejoin and high-density crossings. `docs/sandbox.md:183–186` explicitly limits pedestrian/car interaction and traffic. Keep policies and the driver experiment in the sample. Split advanced effects from navigation. Confidence high on scope, medium on performance.

**Sequence** — Gate A recovery on main, extract narrowly tested fixes from D16 first, then re-evaluate D12 against current main, D13 with job fix, D15 tools and slice separately, D16 optional workloads, D17 one module at a time. Recompute three-dot diffs, rerun prior gates on the actual proposed merge tree and require contribution-policy review after each change. Never integrate the top of the stack as a shortcut.

## 8 Validation

Fedora 43, Linux 7.3.6-100.fc43.x86_64, Intel Core Ultra 5 235U, 15 GiB reported RAM, GCC 15.3.1, Clang 21.1.8, CMake 3.31.11, Ninja, glfw-devel 3.4-5, mesa-libGL-devel 25.3.6-3, libstdc++-static 15.3.1. Native C++17. Isolated Git archives in `/tmp/engine.Gk5Qzp`, temporary test paths and no checkout switches. Details in §21. Exit codes are process status, test counts are CTest registrations.

|Run|Observed result|Meaning|
|---|---|---|
|M Release with benchmarks|configure/build 0/0. Full CTest 8 twice, 6/11 passed both times|All six unit registrations passed including playthrough. Five graphics failures before usable context.|
|M graphics|First GLFW 65544 Wayland connection failed. With Wayland unset and X11 selected, GLFW 65550 could not open :99. Sandbox 120-frame attempt exited 1.|Window lifecycle, render-core, render2d-core, tutorial smoke and real replay blocked. Automatic approval review rejected the outside-sandbox Xvfb retry via PermissionRequest hook, no further reason provided. No driver/frame result.|
|M install and tests/consumer|install, configure, build, run all 0|Exercises installed exports, pool, movement and null mix. No relocated Windows proof.|
|M sanitizer|First attempt with benchmarks refused by CMake line 432 (1, subsequent build 1, empty test 8). Clean sanitize preset without benchmarks configured and built 0. Unit CTest 8, 2/6 pass.|Engine, physics2d, audio and playthrough each hit LeakSanitizer fatal error with ptrace diagnostic. No independent ASan or UBSan violation identified in log. Leak status **unknown**. Repeat on unrestricted CI with leak detection enabled.|
|M Clang static analyzer|0 each on Scene.cpp, SaveGame.cpp, World.cpp (2D) and SpriteAnimation.cpp. No reported warnings.|Targeted default checkers miss the observed semantic and lifetime failures.|
|D12 Release|0/0/0 configure/build/unit, 6/6 in 4.25 s|Includes glTF import. Tutorial gate differs from M.|
|D13 Release|0/0/0, 8/8 in 4.59 s|Adds physics3d and animation3d CPU tests.|
|D15 Release|0/0/0, 10/10 in 10.16 s|Default tools-off build.|
|D16 Release|0/0/0, 15/15 in 11.32 s|Default build, no TSan or real streaming images.|
|D17 Release|First configure 1 DNS failure on Jolt. Authorized retry 0 with hash-checked dependencies. Build 0, unit 0, 22/22 in 40.54 s.|Includes scripted OpenWorld traversal (23.72 s), Jolt barrier, streaming and Lua. GCC -Wnonnull warning in optimized AITests vector assignment. Investigate before Werror, no confirmed null access.|
|D17 installed consumer|Install, configure, build and run all 0. Warning for absent default assets directory.|Includes navigation, behavior, light clustering, physics and missing-model path.|

**Package experiment.** See F17 and §18 for the two archive results.

**Actual microbenchmarks** — M Release, one unpinned run each, exit 0. `benchmarks/Physics2DBench.cpp:5–20` moved 1,000 spaced 8×8 boxes on a 32-unit grid back and forth for 600 ticks, 2.184 s total or 3.640 ms/step mean. No dense contacts, graphics or percentile data. `benchmarks/FoundationBench.cpp:42` reported input_idle median/p95 96.244/143.23 ns per operation and input_burst_256 5,500/5,518 ns. These are orientation data only. Other tasks could affect timing. No current GPU, network, memory high-water, physical-device or soak measurement. Historical D17 `docs/release.md:284–295` quotes about 22 ms p99 on UHD 620 and roughly 1 MB RSS growth per lap despite flat heap. Reproduce before extrapolating.

## 9 Subsystems

Each subsection identifies the implementation, test evidence and decision. §10 specifies failures. §12 links genres. §15 gives executable acceptance. Test names refer to §8 runs or explicitly pending checks.

### 9.1 C++ foundation and boundaries

**V/P.** Ownership by value and unique_ptr, private implementation types and deleted copies are useful conventions. `src/Engine/Memory/Memory.cpp:35–48` resets global scratch and shuts down idempotently. Pool and linear tests, ScopeTest, LogTest and application failure seams run in engine-tests. Keep them. Scratch borrows expire at frame start, never give them to jobs. Pool backing counters cannot measure heap/VRAM. `src/Engine/Core/Log.cpp:18–26` has mutable function statics, unsafe for unsynchronized workers. Bring D16 serialization before jobs. Verify sink replacement and static teardown. Review noexcept functions that allocate, e.g. Scene::DestroyEntity pushes to a free vector. `include/Engine/Scene/ComponentPool.hpp:21–35` publishes sparse index before both vector insertions succeed. Reserve or rollback before exposing. No evidence justifies general allocator replacement or a plugin ABI. All games depend on P1 lifetime tests.

### 9.2 Platform, input and timing

**V fake platform, U physical.** `src/Engine/Platform/Window.cpp:76–96,144–197,234–243` queues resize, framebuffer, scale and focus changes and owns GLFW. `src/Engine/Input/InputSystem.cpp:148–172` samples devices and resets on focus loss. ActionMap, latch, rebinding and recordings are reusable. Raw frame edges do not guarantee one delivery per tick. Idle waits can deliver callbacks before next BeginFrame. Bound rate configuration and derive tick count with remainder tests. Pausing, single-stepping and scaled game clocks need one contract independent of UI and audio. Separate simulation from Application for a true server. F10–F12, P1. Require disconnect/hotplug, DPI, alt-tab, minimized restore and multiple render schedules.

### 9.3 Math, cameras, entities and scenes

**V/P.** 2D projection is Y-down, virtual resolution and aspect fit. Zoom picking fails F07. Dense per-type pools, copied entity views, ordered fixed/update dispatch and a typed bus follow ADR 0001. Swap removal invalidates pointers. The Scene API only knows a closed set of pools. Keep sparse storage, expose extension tables and inspector metadata when needed. SceneManager::Transition (`src/Engine/Scene/SceneManager.cpp:39–60`) stages replacement, unlike direct Load. D12 adds right-handed Y-up camera, radians, quaternions, hierarchy and frustum tests. Prefer metres for 3D and logical pixels for 2D. Use double anchors plus local floats only in streamed worlds. F02–F04, P2 and P3. Reject cycles and stale parents and keep prefabs as versioned templates with remapped IDs.

### 9.4 Render core and 3D

**U GL, V CPU import on drafts, 0 main 3D pipeline.** GL 3.3 core via glad. `src/Engine/Render/RenderDevice.cpp:30–68,87–155,250–306` owns VAO, depth/blend/viewport and immediate draws. Shader, framebuffer and buffer wrappers keep GL private. Window swap owns presentation. No explicit swapchain or command queue is required. F10 covers lifecycle and vertex state. Keep one render owner and stage uploads there.

D12 ADR 0004 describes GGX metallic/roughness, linear data and sRGB color, mip/filter policy, one sun, eight points, four spots, IBL, cascades, HDR intermediate, tone mapping and optional FXAA. Verify output transfer exactly once, masked foliage, transparent sorting, negative scale and fallback materials. D17 adds clustered lights, occlusion, SSAO, SSR, probes and weather. Limit baseline to forward depth, directional plus local lights, one scalable shadow path, sky, cheap fog, instancing, frustum/LOD, optional particles and AA. Disable optional passes individually and measure before retaining. GPU query lag must be reported, avoid synchronous readbacks in gameplay. On resize rebuild attachments transactionally. Context loss may exit with a recoverable diagnostic in v1. P3, D12/17 image checks pending.

### 9.5 Native 2D

**P/U.** `src/Engine/Render2D/SpriteBatch.cpp:167–240` grows buffers, stable sorts by layer, blend, texture pointer then order. Valid for batching compatible sprites, risky for overlapping translucent textures. `src/Engine/Render2D/Tilemap.cpp:60–70,86–100,180–201` changes CPU tiles separately from building chunk buffers, draws every cached chunk. Chunk geometry alone provides no residency, dirty update or view selection. Tiled supports orthogonal embedded content. Keep atlas rectangles, bitmap debug text, particles, debug primitives and Canvas in virtual units. Add explicit painter ordering, pixel snap, parallax transforms, visible dirty chunks and optional 2D light masks. Validate with render2d-core and S2/S3. No 3D transforms required.

### 9.6 Collision, physics and controllers

**V/P.** `src/Engine/Physics2D/World.cpp:57–99,158–268` uses grid candidates, sweeps, masks, ray/box queries, trigger sets and up to three slide iterations. It rejects initial solid overlap. CharacterController::Step handles platform displacement, coyote and buffered jumps. F05 exposes ordinary contact failures. No general rotational dynamics, sleeping, joints or slope shapes here. Preserve for grid games, choose a separate solver only for a real need. D13 adds Jolt static, moving and dynamic bodies, constraints, queries, sleeping/CCD integration, debug geometry and capsule support. Test slopes, fast bodies, stairs, changing supports, initial spawn clearance and cross-cell contacts. D17 vehicle constraints are optional. Enter/exit and suspension tuning belong in game code. P1/P4/P7.

### 9.7 Streaming and generation

**0 M, P drafts.** D16–17 `src/Engine/World/WorldStreaming.cpp:100–270,302` selects by volumes, prioritizes, retains reservations, cancels, quarantines failures and unloads. Terrain and CellCooking separate payloads, LOD and collision. CPU traversal is useful. F13–14 limit claims. Heightfields cannot express stacked blocks or arbitrary cavities. Neither mutable block chunks nor durable tile/voxel deltas were found. Add independent data owners and a common job admission policy. Freeze updates before crossing an unready collision boundary. S3–S5 require deterministic negative-coordinate loads, seam edits, bounded resident and transient memory and fault recovery.

### 9.8 Assets and content pipeline

**V/P.** `src/Engine/Assets/AssetManager.cpp:30,80–99,189–228,320–379` caps source reads at 64 MiB and checks paths and type. `src/Engine/Assets/StbImageImpl.cpp:25–26,55–59` checks dimensions and 64 MiB decoded output. Output caps alone do not bound decoder scratch. Missing-data placeholders help iteration. The cache is path based, some loaders decode before registration (audio line 383), development working-directory discovery precedes executable assets. Prefer an explicit immutable shipping manifest. D12 cgltf, D15 polling reload, D16 PackedArchive and AssetCooker are starting points. Add dependency tracking, stale-result rejection, hard errors for required assets and staged fallback for optional assets. F03/F06/F13. AssetTest, import and jobs tests plus P2/P5 corruption and relocation checks.

### 9.9 Animation, AI and gameplay

**V/P.** Sprite states, clip playback, timers in game code, deferred stack, camera follow, events and checkpoint tracker enable platformers. F04/F06/F11 apply. D13 supplies blending, skeletal state machines, events, skinning and optional root displacement. Keep animation queries pure where possible, attach props to named sockets and assign one motion authority. D17 `src/Engine/Navigation/{NavMesh,Crowd,TileStreamer}.cpp` and `src/Engine/AI/{BehaviorTree,Traffic}.cpp` supply paths, behavior instances and traffic. Verify dynamic door blockers, path invalidation, line-of-sight and audio stimuli. Schedule distant AI less often. Navigation and perception queries can be shared. Fear, objectives, dialogue, enemy choices, missions, inventory, recipes and vehicle policy stay in samples or game libraries. P4/P7.

### 9.10 Audio, UI, accessibility and scripting

**V null mix, U devices, P UI, 0 M scripting.** `src/Engine/Audio/AudioSystem.cpp:48–160` manages voices, looping, volume buses, focus, pause and collection. Encoded assets live in memory. Test long-track bounded streaming, voice stealing, device removal/reopen, listener orientation, distance and null fallback. D13 spatial playback and D17 reverb/occlusion need listening tests. `src/Engine/UI/Canvas.cpp` and UIRenderer plus the sample menus demonstrate HUD and focus. Require scalable glyph coverage, external string keys, captions, remapping, independent volume, sensitivity and reduced motion. Separate editor ImGui. Native C++ first. D16 Lua pilots designer reload with caps, not hostile-code isolation. F11/F16, S1/S6.

### 9.11 Networking

**0 runtime on all inspected tips, Plan P8.** No session transport, replication, remote ownership, protocol fixtures or server target found in target lists and authored source. ActionRecording, jobs and scene serialization are useful seams only. Do not stream memory images or depend on synchronized Jolt. Design IDs and command validation now, build the optional module against S7 later. See §14 for failure handling and §17 for budgets.

### 9.12 Persistence

**V/P.** `src/Engine/Gameplay/SaveGame.cpp:324–397,415–449,488–551` validates typed fields, versions and checksum, flushes temp data, keeps backup and renames. Directory sync ignores errors, backup copy can destroy the only good generation. Signal durability level and failure explicitly. F01–03. Distinguish game slot schemas, per-user controls, authored scene templates and disposable cooker cache. Action hashes are debugging aids. Snapshot replay only when a debugging workload demands it. No rollback requirement.

### 9.13 Tools and developer experience

**P.** Tutorial snippets, Sandbox, sample playthrough, generator/package scripts, debug draw and tests/consumer are worth keeping. Snippet identity is weaker than an independent build. D15 profiler, log history, GPU queries, inspector and hot reload help, but no verified general play/stop authoring transaction or complete undo stack. Prefer external modeling and tile editors plus focused in-process debug tools. F02/F09/F15 and §18.

### 9.14 Concurrency and memory

**V synchronous baseline, P draft workers.** Keep scene, GL, frame arena, cache publication and input on one owner. Main has audio backend activity, no generic loader pool. D16 JobSystem uses packaged tasks and a bounded queue, rejects self-waits via WaitIdle. Arbitrary future waits inside jobs can still starve a pool. D17 Linux scheduling hint (`src/Engine/Jobs/JobSystem.cpp:14–26`) is best effort. Account for Jolt workers and device threads. F13–14. Track queue age, retained cancellations, peak decoder allocations, upload time, RSS and live counters separately. Physics candidate sets and SpriteBatch allocations are profiling leads only.

### 9.15 Build and distribution

**V Linux install, P portability.** Build presets, generated header TUs, warning options and install exports are assets. `cmake/GameEngineConfig.cmake.in` requires OpenGL and GLFW even for logic users. D17 `CMakeLists.txt:49–53,223–230,730–737` also includes Jolt/Lua/Recast and exports Jolt even for a simple SDK configuration. A static linker can drop unused objects but configuration, downloads and ABI dependencies remain. F09/F15, P0/P2/P9. Maintain notice provenance, check archives on clean hosts, remove stale GLM prerequisite from contribution text after dependency confirmation.

### 9.16 Tests, safety and maintainability

**V/P.** Failure seams, death testing, integration hashes, source fixtures and image comparisons are a stronger base than target-count metrics. `.github/workflows/ci.yml:35–83,146–175,214,249,280–291` defines multiple toolchains, image, platformer and audio TSan work. None of that substitutes for current head execution. Corpus tests are bounded examples. F01–F08 are counterexamples to current coverage. Separate third-party patches from gameplay PRs, reduce sample translation units by extracting pure level, save and input adapters, and remove dead code only after reference/build checks. Replace dated status prose with a commit-indexed evidence ledger. No repository-wide vulnerability, leak or licensing clearance inferred.

## 10 Findings

Severity describes harm. Priority describes scheduling. Critical blocks release through safety or data loss, High blocks a capability, Medium permits unrelated work, Low is refinement. P0 immediate, P1 foundation, P2 later delivery, P3 optional. Confidence concerns evidence, not probability. M+D17 means tested independently at both tips unless explicitly described as static. Short task suffixes below use the prefix **ENG-** in §15. Tests performed in temporary harnesses use normal APIs and the existing failure seam, without modifying repository tests.

|ID · severity / priority · confidence|Affected evidence and observed vs expected|Repair, dependency and falsifiable regression|
|---|---|---|
|F01 Critical P0 High|M+D17 `src/Engine/Gameplay/SaveGame.cpp:434–447,530–544` SaveFile::Read/WriteFileAtomic. Corrupt primary recovered from backup, next failed write destroyed that backup. Both generations unreadable. #14 review lead reproduced.|P0-002 rotate only verified primaries via durable staging. Every fault after fallback must leave at least one valid generation.|
|F02 High P0 High|M+D17 `src/Engine/Scene/Scene.cpp:7–20,43–49,89–100` CreateEntity/IsAlive/Clear. Old handle becomes live and equal to a different entity after Clear. D17:127–139 resets records too. #10.|P1-001 include world epoch or equivalent. Test same slot after clear/transition and foreign scene rejection. Required before editor, saves and remote IDs.|
|F03 Critical P0 High|M+D17 `src/Engine/Assets/PicoJsonImpl.cpp:14–55` Flatten and `src/Engine/Assets/JsonAsset.cpp:66–94` GetArraySize infer cardinality from leaves. `src/Engine/Scene/SceneSerializer.cpp:136–161` Load accepts false as entities and erases live data. A componentless entity disappears on round-trip. D15 WatchScene amplifies this. #8/#9/#10.|P0-003/004 preserve types and lengths, stage commit. Empty entities at start/middle/end must round-trip. Invalid input preserves live state and diagnostic location.|
|F04 High P0 High for code path|M `src/Engine/Scene/Scene.cpp:64–100` AddSystem/ClearSystems vs direct vector iteration, D17:116–139. A running callback can invalidate its own callable and iterators. No crash induced. Separately `include/Engine/Scene/EventBus.hpp:36–52` copies callbacks. Mutable subscriber count stayed 1 after two publishes on M+D17. #10.|P1-002 defer system edits and retain subscriber identity. Verify removal, nested publish, exception and two ticks under ASan.|
|F05 High P0 High|M+D17 `src/Engine/Physics2D/World.cpp:168–176,190–231` BoxCast/Move. Rounding a contact back into a solid causes subsequent initial penetration exception. A downward diagonal hits a one-way side and stops early. #11 leads reproduced.|P1-003/004 conservative outward rounding and top-only rule. Repeat fractional landings and side pass with support motion.|
|F06 High P0 High|M+D17 `include/Engine/Animation/SpriteAnimation.hpp:67,135–139` and `src/Engine/Animation/SpriteAnimation.cpp:62–77,181`. Copy of a running state machine shares original clip address despite owned deque. Dangling after owner dies. Loop shortcut resets relative frame. #14.|P1-005 define copy/move or delete unsafe operations, preserve phase. Equal duration leap and small steps must agree.|
|F06b High P1 High|M AssetManager::Shutdown destroys slot generation history. The old text handle resolves to unrelated content on reuse. See probe 2 below. D17 passes.|P2-001 port D16 correction early and test foreign owners.|
|F07 High P1 High|M+D17 `src/Engine/Render2D/Camera2D.cpp:55–83`. Zoom narrows projection but scale terms omit zoom. At 2× center maps to (320,180) instead of (640,360). #9.|P1-006 compare against projection at known pixels and DPI, not just inverse round-trip.|
|F08 High P0 High for code, runtime reach depends on data|M `src/Engine/Scene/SceneSerializer.cpp:193–194` and `src/Engine/Render2D/TiledLoader.cpp:59–88,105–117` cast doubles before representability checks, add signed dimensions, consume only tileset zero. `src/Engine/Gameplay/SaveGame.cpp:471–485` buffers an entire save. Main parser lacks D16 preflight. Wrong shape in `src/Engine/Input/ActionMap.cpp:685–747` may clear bindings. #8/#9/#14.|P0-003/005 introduce typed limits and bounded reads. Reject excess counts, invalid numerics, extra tilesets and malformed bindings before allocation/mutation.|
|F09 High P0 High|M and draft samples, #18 and §6. Static runtime assumption breaks clean GCC builds on affected Fedora profiles.|P0-001, run Fedora clean matrix and packaged executable.|
|F10 High P1 Medium|M `src/Engine/Core/Application.cpp:220–253` releases the window before derived members destruct after failed Initialize. `src/Engine/Render/RenderDevice.cpp:59–66,262–281` deletes VAO without checking context and enables attributes without disabling obsolete ones. `src/Engine/Render/IndexBuffer.cpp:58,79` element uploads depend on VAO state. Window::Destroy calls glfwTerminate per instance. #6/#7. Driver outcome untested.|P1-007 and P3-001. Reject second live window or share lifetime, enforce scoped GL cleanup. Core-profile debug trace through failure and layout switch must be clean.|
|F11 Medium P1 High for source|M `samples/Platformer2D/PlatformerGame.cpp:444,631,1459–1464,1535,1671–1674,1758–1763`. Focus pause changes simulation separately from recording. Prior available total absent on later-level continue. `src/Engine/Gameplay/CharacterController.cpp:25–37` release before buffered launch can lose tap. #11/#14, not replayed here.|P1-008/009. Compare forced focus replay, uninterrupted/continued HUD and buffered tap vs hold apex.|
|F12 Medium P1 Medium|M `src/Engine/Core/Application.cpp:39–45,133–190` waits after sampling and repeatedly subtracts fixedDelta. Potential missed wake-up edges and lost tick from floating remainder. Fails to bound impractical finite rates. #5. ActionLatch:246–260 addresses frame-to-tick consumption only.|P1-008 fake exact-boundary, stall, wake and rate tests. Define tolerated remainder and dropped-time telemetry.|
|F13 High P2 High for code|D16/D17 WorldStreamer::Update and JobSystem::Submit at §7 D16, D17 lines 254 and 96–98. Queue-full exception escapes normal admission path. Permanent failed-key set grows with unique failures. No shared-pressure run.|P6-001 retry capacity, cap diagnostics and quarantine, test a saturated shared pool, cancellation and shutdown.|
|F14 Medium P2 High|D17 `samples/OpenWorld/main.cpp:341–377` permits preemption overruns. Historical GPU p99 above target (§8), payload excludes parts of process. No proof of general frame budget.|P7-004 and P9-001 track wall and CPU independently. Reject a missed wall gate even when work passes.|
|F15 High P0 High|All drafts §7 red checks. D12 conflict, D17 warning §8. M Gate A evidence expired on merge and omits critical cases. `.github/workflows/ci.yml:146–175` OS definitions do not prove portability.|P0-006/007 require green executed gates, reviewed merge trees and release artifacts.|
|F16 Medium P2 High|D16 ADR 0009:31–40 and LuaRuntime::Update:456–468. Failed tick can leave partial effects, reload restarts local state. Trusted prototype only.|P5-004 host command transaction or explicitly exclude stateful scripts. Fault test retains host invariants.|
|F17 Medium P1 High|M scripts/package_platformer.py:129–142. Same staged files, unequal archive digests in two runs. See §18.|P9-003 normalize metadata and compare signed manifests.|

Additional review backlog folded into these tasks: Event and pool allocation failures (§9.1), transparent sprite order (§9.5), shipping asset root ambiguity (§9.8), unsynchronized mutable logging (§9.1) and unsupported input/device paths. These are risks, not independently reproduced crashes. P2–P8 tasks labeled new capabilities cover missing features without assigning fictitious bug severities.

### Reproduction notebook

All three disposable C++17 executables exited 0 as observation harnesses. Their printed values, not process status, establish failures. Link commands in §21. Repeat the following in fresh processes with a private temporary directory.

1. **probe** — create Scene, create entity a, Clear, create b. Print a==b and IsAlive(a), both 1. Load `{"format":"GameEngine.Scene","version":1,"entities":false}` into that scene, success 1 and count 0. With SaveData n=1 then n=2 use SaveFile::Write twice, replace just the temporary fixture primary with text `broken`. Read yields fromBackup=1. Call `Engine::Testing::FailNextAtomicWrite(1,true)`, write recovered data, Read again. Write=0, Read.Ok=0. Existing `src/Engine/Tests/GameplayTest.cpp:679–736` tests recovery and failures separately. The combined sequence exposes F01.
2. **more** — in separate Physics2D worlds move (0,-20,10,10) by (0,20) onto (0,0.1,100,10), then (1,0). Observed `initial penetration`. Move (0,0,10,10) by (20,30) against oneWay (20,20,10,10). dx=10 instead of 20. Start a looping clip of two 1 s frames, copy the state machine, compare GetAnimator().GetClip() addresses while both live, equal. A standalone animator Update(1) then Update(10) returns frame 0 instead of 1. Save and reload one empty entity, success=1 count=0. Load README.md as TextAsset from the main archive, Shutdown, load LICENSE, probe old handle. M returns a live pointer, D17 rejects it. `src/Engine/Assets/AssetManager.cpp:371–379` clears generations on M. D17:374–382 preserves them. Treat this #8 defect as **F06b High P1 High**, port the D16 fix in P2-001.
3. **cam** — default Camera2D, SetZoom(2), WorldToScreen(GetPosition()) yields (320,180). Subscribe a mutable lambda with value-captured i=0 writing ++i to an external counter. Publish the same int twice. Observed 1, expected 2. Existing `tests/render2d/Render2DTests.cpp:121–141` checks letterboxing at default zoom.

## 11 Scores

0 absent, 1 design or isolated proof, 2 partial functioning with major gaps, 3 integrated and behavior-tested baseline, 4 documented and hardened release candidate, 5 proven release gates. **?** means insufficient evidence, **N/A** deliberately excluded. Scores assess present capability, not projected work. A design that exists only in this new proposal contributes zero. No percentages. Overall uses the highest common usable tier subject to unresolved release blockers, not a mean. Coverage is 16/16 areas examined, 5/5 categories mapped, one physical host with no usable GL session. Differences in test scope preclude ranking by pass counts.

|Area|M|D17 standalone|Constraint|
|---|---:|---:|---|
|Core runtime|3|3|Lifetime and teardown exceptions|
|Platform/input|2|2|Physical behavior ?, F10–12|
|Math/scene|2|2|F02–04, F07|
|GL core / 3D|2 / 0|2 / 2|CPU import tested, real graphics here ?|
|Native 2D|2|2|Painter order, conversions, full-map work|
|Collision 2D / physics 3D|2 / 0|2 / 3|F05, 3D root binding and stress|
|Streaming / editable voxel|0 / 0|2 / 0|F13, no block store|
|Assets|2|3|F06b fixed on tip, manifest and trust pending|
|Animation / AI / game flow|2 / 0 / 3|2 / 2 / 3|F06, no authored AI workflow|
|Audio / UI / scripting|2 / 2 / 0|3 / 2 / 2|Physical audio ?, F16|
|Networking|0|0|Missing transport and authority|
|Persistence|2|2|Critical F01/F03|
|Tools and developer experience|2|2|Independent workflow unproven|
|Jobs / performance evidence|0 / 2|3 / 2|Bounded jobs, incomplete end-to-end budgets|
|Build and distribution|3|2|Linux consumer passes, D17 mandatory deps|
|Test and reliability|2|2|F15, leaked-resource gate unknown|
|**Foundation across runtime systems**|**2**|**2**|Core tests do not cover state integrity|
|**Overall**|**2**|**2**|D17 adds breadth, inherits blockers|

## 12 Capabilities

U = compact urban, V = voxel, T = tile survival, H = offline horror, C = cooperative horror. This table uses numeric maturity **M → D17**, not the §2 V/U verification codes. Shared rows apply to every named category. Owners describe code boundaries. Task suffixes refer to §15. Reference scripts are defined in §16.

|Category · score M → D17|What a developer could start today|Blocking distinction|
|---|---|---|
|U · 0 → 2|D17 walking/driving prototype|No dependable saved district, agent and frame gates|
|V · 0 → 1|D17 terrain and job experiments|No block volume editing, mesh or sync|
|T · 2 → 2|M finite tile platformer and editing experiments|No coordinated editable residency, crafting/persistence slice|
|H · 1 → 2|M interaction logic prototypes, D15 courtyard devices|No qualified first-person, perception and atmospheric checkpoint workflow|
|C · 0 → 0|Offline design experiments only|No authoritative session, regardless of renderer|

|Genres and capability|Evidence · score|Priority · owner|Acceptance · tasks|
|---|---|---|---|
|All · input, clocks, actions, stable identity, scene transitions|§9.2–3 · 2→2|P0/P1 core|stale rejection and equivalent ticks S1/S2 · P1-001/002/008, P2-002|
|All · saves, settings, recovery, content packs|F01/03/08 · 2→2|P0/P1 core/tools|interrupted resume, relocatable game · P0-002–005, P2-003/004|
|All · HUD, fonts, audio, accessible controls|§9.10 · 2→2|P1 UI/audio|caption, focus, controller, mute S1/S6 · P4-003/004|
|U V H C · cameras, materials, lighting, shadows, visibility and post|D12 §7 · 0→2|P1 render|S2 mixed passes, S6 lamp image · P3-003–005|
|U V H C · body queries, characters, triggers, attachment and animation|D13 §7 · 0→3 for physics|P1 physics/gameplay|stairs, door, lift, event timing S2 · P4-001/002/005|
|T · atlas/batch, pixel camera, tile collision, sprite clips, particle/parallax/light|§9.5–6 F05–07 · 2→2|P1 2D|S1 painter oracle, S3 changed tiles only · P1-003–006, P3-002, P6-003|
|T V · seeded chunks, edits, neighbors, collision and disk deltas|§9.7 · 0→1 shared substrate|P1 tiles, P2 optional voxels|S3/S4 seam and restart · P6-001–005|
|T V · resource pickup, crafting, inventory, local simulation|sample pickups only · 1→1|P1/P2 game|no duplication on resume S3/S4 · P6-006|
|V · palette blocks, DDA ray, hidden faces, lighting and remesh|absent · 0→0|P2 voxel module|S4 ray and mesh oracle · P6-004/005|
|U · partition, async, rebasing, LOD, occlusion, environmental sound|D16/17 · 0→2|P2 optional world|S5 travel bound · P6-001, P7-003/004|
|U · third person, enter/exit, vehicles, paths, pedestrians, traffic, map, event scripts|D15/17 · 0→2|P2 navigation/urban game|S5 blocked exit and resumed mission · P7-001/003|
|H C · first person, manipulation, doors, enemy senses, fog, spatial ambience, checkpoint|D15 third person and D17 effects · 1→2|P1 gameplay/horror game|S6 encounter, blocked door, no duplicated trigger · P4-005, P7-001/002|
|C · direct session, server AI, replicated items/doors, prediction, late join, reconnect|§9.11 · 0→0|P2 network/game|S7 converged state after loss · P8-001–004|
|T V · interest-managed authoritative edits and chunk baselines|absent · 0→0|P3 network/module|conflict and resync S7 extension · P8-005|

## 13 Decisions

External checks dated 2026-12-14. These ADR proposals complement existing records. Versions are repository pins or observed candidates, never authorization to update. Revalidate exact archives and release notes before adoption.

1. **A1 — C++17 static modules.** Keep current consumer and [CMake export model](https://cmake.org/cmake/help/latest/guide/importing-exporting/index.html). A single all-feature target is cheap now but forces desktop discovery everywhere. Split internal targets, retain aggregate alias. DLL discovery and ABI versioning earn their cost only for separately shipped binary extensions. Prove with an offline simulation-only configure. Keep [GLFW lifecycle](https://www.glfw.org/docs/latest/intro_guide.html) and [context rules](https://www.glfw.org/docs/latest/context_guide.html) behind Window. A custom platform backend or SDL switch needs demonstrated input/platform gaps.
2. **A2 — keep sparse storage.** Extend ADR 0001 with deferred mutation, identity domains and inspectors. Plain lists are simpler only for single-purpose samples. [EnTT](https://github.com/skypjack/entt) offers registry and storage facilities. The existing ADR's characterization as requiring archetypes is misleading. Avoid migrating serialization and views for fashion. Revisit with profiled iteration cost or component extension friction in two real games.
3. **A3 — GL forward and cooked interchange.** Preserve D12 CPU/GPU split, cgltf 1.15 pin 85cd623 (MIT). Validate against [Khronos glTF 2.0](https://registry.khronos.org/glTF/specs/2.0/glTF-2.0.html) and [Tiled JSON](https://doc.mapeditor.org/en/stable/reference/json-map-format/). A custom general parser increases ownership, a broad importer like Assimp increases test surface. Prefer Blender export and a strict supported subset. Deferred, clustered or explicit API work needs a captured GPU bottleneck that survives resolution, culling and light-count sweeps. Keep D17 clusters behind a measured preset.
4. **A4 — two physics contracts.** Current swept rectangles are small and controllable for authored tiles. [Box2D](https://box2d.org/documentation/) ([MIT source](https://github.com/erincatto/box2d), [3.x releases](https://github.com/erincatto/box2d/releases)) merits a separate adapter only if rotations, joints and moving piles become requirements. For 3D retain [Jolt](https://github.com/jrouwe/JoltPhysics) MIT 5.6.0 plus reviewed backport for parity, compare [5.7.0](https://github.com/jrouwe/JoltPhysics/releases) in a separate compatibility build. A custom 3D solver or second backend doubles contact and debugging obligations. Remove patch only after barrier, stress, packaging and gameplay comparisons. Keep grid A* for 2D. [Recast/Detour](https://github.com/recastnavigation/recastnavigation) [v1.6.0](https://github.com/recastnavigation/recastnavigation/releases) zlib plus marked patch is justified for irregular walkable surfaces. Check upstream activity before accepting maintenance of the fork.
5. **A5 — audio and scripting.** Favor existing miniaudio 0.11.23 (MIT election) and local Vorbis fix over a new mixer or middleware licensing burden. [Upstream releases](https://github.com/mackron/miniaudio/releases) include 0.11.26. Diff decode/device changes before pin updates and rerun malformed corpus plus physical tests. Prefer native APIs and versioned data. D16 [Lua 5.5.1](https://www.lua.org/bugs.html) has upstream bug entries. Inventory applicability to enabled libraries, retain [MIT notice](https://www.lua.org/license.html), allow reviewed scripts only. Adopt only after a designer proves faster, reliable reload than a data table. Alternative is retaining native state machines.
6. **A6 — world data.** Start with deterministic uncompressed packs, atomic snapshots and bounded deltas. Compare rewrite amplification and recovery with [SQLite journaling](https://www.sqlite.org/atomiccommit.html) before building a custom transactional store. Switch if concurrent updates or crash tests require it. Keep voxel storage optional. [Meshing analysis](https://0fps.net/2012/06/30/meshing-in-a-minecraft-game/) motivates hidden-face extraction first, greedy rectangles only across identical material, light and orientation when upload reduction beats remesh cost. Verify against the simple mesher.
7. **A7 — transport trial.** No current stack. Shortlist [GameNetworkingSockets](https://github.com/ValveSoftware/GameNetworkingSockets) [v1.6.1](https://github.com/ValveSoftware/GameNetworkingSockets/releases), BSD-3-Clause, reliable and unreliable messages and encryption. Check [OpenSSL/protobuf build costs](https://github.com/ValveSoftware/GameNetworkingSockets/blob/master/BUILDING.md), certificate trust and per-OS restore before pinning. A TCP-only prototype simplifies setup but ordered loss can stall snapshots. Raw UDP puts congestion and security on the team. Prototype [snapshot interpolation](https://gafferongames.com/post/snapshot_interpolation/) over a replaceable adapter, keep public hosting disabled if trust is unresolved. Revisit a platform service if NAT traversal, moderation or identity dominates.
8. **A8 — tools.** Keep D15 optional ImGui v1.91.9b (MIT, pin f5befd2), plain native debug interfaces and built-in scope timers. External editors plus validation are cheaper than a general standalone editor. A standalone tool becomes justified by measured repeated authoring work or hot-reload failures. Validate zero DevUI symbols in end-user binaries. §17 combines sanitizers, including explicit [numeric conversion checks](https://clang.llvm.org/docs/UndefinedBehaviorSanitizer.html), with behavioral probes because static inspection missed real failures.

## 14 Target architecture

**Proposed from M and selected draft deltas.** Arrows indicate dependencies. Presentation observes simulation. Optional modules never own the core loop.

```mermaid
flowchart TD
  Projects[Independent games] --> Client[Desktop host]
  Projects --> Rules[Game rules]
  Server[Optional headless host] --> Rules
  Server --> Net[Session and replication]
  Client --> Platform[Window input and audio devices]
  Client --> Views[2D and 3D presentation]
  Tools[Cooker and dev tools] --> Schemas[Content schemas and asset IDs]
  Views --> GL[GL device and upload queue]
  Views --> Sim[Scene and fixed simulation]
  Rules --> Sim
  Rules --> Modules[Tile voxel navigation and perception modules]
  Net --> Sim
  Modules --> Sim
  Modules --> Jobs[Bounded jobs and archive reads]
  Sim --> Physics[Selected physics adapters]
  Sim --> Schemas
  Jobs --> Core[Core math diagnostics and IO]
  Physics --> Core
  Schemas --> Core
  Platform --> Core
  GL --> Core
```

### Proposed layout and migration

```text
CMakeLists.txt, cmake/                    keep aggregate, add component exports
include/Engine/, src/Engine/              keep public/private mirror
  Core/ Memory/ Math/                     retain platform-independent pieces
  Core/SimulationHost.*                  NEW tick runner, put GLFW loop in client target
  Platform/ Input/ Audio/                 retain devices, split actions and audio commands
  Scene/ Gameplay/                       evolve pools, SaveGame and controllers
  Scene/Identity.* Assets/Manifest.*      NEW IDs, versions and lookup
  Render/ Render2D/ Physics2D/ UI/        evolve existing modules
  Render3D/ Physics3D/                    import D12–13 selectively
  Jobs/ World/ Scripting/ Navigation/     import D16–17 behind options
  Tiles/ Voxels/ Net/                     NEW opt-in modules
tools/AssetCooker/                        D16, add validate and manifest commands
tools/DevUI/                              NEW home for D15 tools
samples/Platformer2D/ Sandbox/             retain small baselines
samples/Scene3D/ OpenWorld/                D15 and D17 validation
samples/TileLab/ BlockLab/ SignalHouse/   NEW independent consumers
templates/Game/ tests/contracts/           NEW starter and cross-target fixtures
```

1. Start with target source lists and include rules. Preserve `GameEngine::Engine` and header paths. Split Core/Sim first, move Physics2D debug drawing out of the solver TU, separate device-linked asset work from lookup and action snapshots from polling. Verify a null consumer after each step.
2. Add optional targets and private links. A 2D-only build must not configure Jolt/Lua/Recast. A server must not find GLFW/GL or load sound devices. Guard package dependency discovery by exported component. Static ABI changes require clean downstream rebuilds. Version API breaks and offer compatibility overloads for one minor where safe.
3. Integrate D12 math/import before GL draws. Preserve v1 fixture reads and default v1 output for compatible 2D. Add D13 physics after validating dependencies. Bring in tools without installing test seams. Extract D16 admission, archive and script work separately. Port D17 features by measurable need. Keep prior tests passing at each step.

### Ownership and state

- Client owns context. Construct device → store → presentation → game. End submission, cancel and drain jobs, stop voices, detach watchers, release worlds and GPU objects while current, destroy device then window. Roll back partial initialization with guards. Unique ownership by default, shared immutable data while jobs/voices retain it. Observers unregister through lifetime tokens. No raw GL handles in jobs or saves.
- Runtime ID = world instance + slot + generation. Persistent ID = immutable project identifier or world-cell + local ID. Session ID = spawn ID + incarnation. Map explicitly, retire wrapped generations. Resolve references in two passes and reject cycles. Physics writes world roots, visual children use local offsets. Store previous/current transforms for presentation, reset both on teleport.
- Tick order is snapshot commands → validate intent → movement/physics → contacts → post-physics rules/AI → commit structural edits → publish snapshot. System order explicit and logged. Callback changes visible next dispatch, recursion bounded. Emit trigger enter/exit once per pair and tick, stable ID order. Timers use tick deadlines with separate UI clock. Replay stores build/content ID, fixed rate, seed, sequence and diagnostic hashes.
- Asset key = ID + import settings + dependency hashes + cooker/schema version + platform. Jobs read immutable requests with cancellation tokens. Owner accepts only matching generation/revision and in-budget upload. Coalesce duplicate requests and reserve decode, staging and GPU bytes before submission. Return Busy on pressure. Never block rendering on pool work. Release retired reservations on completion. Prioritize collision and near-view data, evict far unpinned LRU with hysteresis. Pin dirty data until successful durable write. Bound retries, report quarantine.
- Tile/voxel store owns cells. Generate from integer coordinates, saved seed, algorithm version and per-cell streams independent of worker order. Apply journal deltas before collision/mesh creation. Track neighbors sampled for light and faces. Coalesce edits and reject stale results after unload. Backpressure edits before memory exhaustion. Urban levels use baked geometry and navigation instead of a block grid.

```cpp
// Signed integer coordinates and positive chunk size N. Correct truncation toward zero.
auto q = coordinate / N;
auto r = coordinate % N;
if (r < 0) { --q; r += N; }
// N=32 gives -33 -> (-2,31), -32 -> (-1,0), -1 -> (-1,31).
// Publication compares world, chunk revision and all sampled neighbor revisions.
```

### Optional co-op boundary

Private 2–4 player pilot including listen host, invitation and direct endpoint. Cheap deployment, host departure ends play. Separate headless process for CI and potential later deployment. Host uses same command route as peers. Sessions progress through connect, protocol/build/schema/content negotiation, authenticated admission, baseline, ready, play, timeout, bounded resume or clean close. Use transport-provided verified identity or provisioned trusted credentials. Disable public internet exposure pending service trust and privacy review.

Use versioned length-delimited messages with explicit byte order, sequence, tick and bounded counts. Reject invalid lengths before allocation, nonfinite transforms, stale IDs, duplicate operations and out-of-window commands. Host alone commits transforms, AI, inventory, doors, RNG and saves. Validate ownership, range, visibility, cooldown and availability. Reliable ordered events for spawn, inventory, accepted edits and checkpoints, separate bulk lane for chunks. Unreliable sequenced inputs and snapshots with acknowledged deltas, periodic keyframes and bounded interpolation. Predict local movement only if needed, reconcile and replay unacknowledged commands. No global rollback.

Filter by room/cell, prioritize nearby actors. Per-peer byte/token budgets and bounded queues. Drop obsolete snapshots, resync if history expired, close persistent overload. Join at a baseline tick then replay newer durable events and verify digest. Revoke control on timeout, expire resume tokens, refresh baseline on world change. Record delay, loss, queue age, denial categories and corrections without credentials. Defer lobby service, accounts, relay, public matchmaking, voice moderation, dedicated hosting, migration and advanced anti-cheat separately.

## 15 Roadmap

**Execution contract.** Audit phases are distinct from historical P00–25. Each checkbox is one proposed PR including tests, docs, evidence and migration notes. For L split fixtures and implementation behind a disabled flag if needed. S = 1–3, M = 4–8, L = 9–16 experienced engineer-days before cross-platform hardening. Finding references inherit severity and linked work from §10. New capabilities have no defect severity. Target M successors unless D specifies source branch. Paths such as Scene/Scene.cpp resolve under src/Engine/ and corresponding headers under include/Engine/. A leading + marks new work. A suffix like P1-003/004 denotes both tasks in that phase. Source paths in findings and sections 7–9 are part of each linked task specification. Phase scope and prerequisites apply to every row. “After” lists additional task suffixes. Preserve old fixtures by default. Done requires stated checks, enabled prior gates, no new warnings and evidence on the reviewed commit.

### Phase 0 — recover a trustworthy baseline

All genres, M. No feature integration. Start build/CI and save work concurrently. Exit when corruption probes fail safely, clean Fedora builds and every stack base has current evidence. Runner access remains an external risk.

- [x] **ENG-P0-001 Fedora bootstrap · P0 S · F09 #18.** Update §6 commands and contribution prerequisites. Add a CMake static-runtime packaging option with link probe and clear failure. Make choice explicit in scripts/package_platformer.py. Test default without archive and static with/without it. Only unsupported explicit static may fail, at configure. **Done:** `7faa7ee`; verified in a clean `fedora:43` container and the new CI job.
- [x] **ENG-P0-002 protect last good save · P0 M · F01.** Gameplay/SaveGame.cpp SaveFile::Write validates primary before rotating a staged backup. Keep generic WriteFileAtomic callers separate. Refuse newer primary, propagate sync errors and retain v1 checksum. Extend GameplayTest.cpp:679–736 across missing, corrupt, recovered, disk-full and both crash stages. Reopen after every fault and recover previous or new valid generation. **Done:** `8fb807d`.
- [x] **ENG-P0-003 typed bounded JSON · P0 M · F03/F08.** Assets/JsonParser.hpp, PicoJsonImpl.cpp and JsonAsset.cpp preserve kind, count and escaped paths. Reject duplicates, ambiguous keys and trailing content. Port D16 depth/node limits. Test empty containers, dots, wrong kind, boundary+1, all v1 fixtures. Replace per-field full scans. **Done:** `56d9bec`.
- [x] **ENG-P0-004 atomic scene decode · P0 M · F03 after P0-003.** SceneSerializer::Load and SceneManager::Transition build temporary validated storage, check exact counts, commit only on success. Test zero, trailing empty, mixed and 1,000 empty entities, wrong entities type and newer version. Preserve previous scene and handlers on failure, carry into D12 v2. **Done:** `bc2889f`.
- [x] **ENG-P0-005 validate schemas · P0 M · F08 after P0-003/004.** +Assets/CheckedValue.hpp checked integer, finite float and product readers for TiledLoader, SceneSerializer and ActionMap::LoadBindings. Cap Gameplay/SaveGame.cpp ReadFile. Require one supported tileset and typed arrays. Test fractional and oversized dimensions, extra sets, unsupported flags, malformed bindings and memory limits under sanitizers. No invalid file changes live values. **Done:** `dc87a0c` (checked reader added in `bc2889f`).
- [x] **ENG-P0-006 restore required checks · P0 M · F15.** Publish config, SHA and actual test counts in `.github/workflows/ci.yml`, require non-skipped graphics on the designated host and fail on sanitizer logs or missing JUnit; isolate trusted runners from unreviewed PRs. **Implemented:** `6932666`, `d320fd6`, `c4cd808` (tested head SHA + clean missing-JUnit failure) and `#25` (Windows Release package structure check). **Done:** two complete green hosted runs on final candidate `3cf71ba`: push `51545516224` and `workflow_dispatch` `51549902221` (15 jobs each, plus 2 expected opt-in skips; Linux, Clang, sanitizer, Fedora, graphics, platformer, 3D slice, sandbox, DevUI, TSan, 3D sanitize, format and Windows MSVC all green). Evidence: [`evidence/audit-followups-2026-12-24/`](evidence/audit-followups-2026-12-24/README.md). macOS is unsupported under ADR 0012 and has no job.
- [x] **ENG-P0-007 stack manifest · P0 S · F15 after P0-006.** Recompute §5 matrix in +docs/integration.md. Compare c85deba, cd7fd9e, 7e82506 and 1e8122e. Record merge-tree conflicts and extraction of 98932fb and D16 cache fix. Every proposed target has zero unexplained inherited reversions and a baseline test log. **Done:** [`docs/integration.md`](../docs/integration.md).

### Phase 1 — stabilize runtime behavior

All, especially T. Independent defect work may start on M. Serialize Scene edits with P0-004. No ECS or collision rewrite. Exit on passing §10 probes, sanitizer and context/input lifecycle runs. Risk is breaking implicit consumer contracts.

- [x] **ENG-P1-001 lifetime domains · P0 M · F02 after P0-004.** Scene/Entity.hpp, Scene.cpp and ComponentPool.hpp include world epoch in validation, retire wrapped generations, reserve before publication. Rebuild SDK, never serialize slots. Destroy/reuse, clear/recreate, foreign scene and failed allocation cannot affect replacements. **Done:** `ebf3fcf`.
- [x] **ENG-P1-002 safe dispatch · P0 M · F04 after P1-001.** Scene.cpp and EventBus.hpp queue changes through outer dispatch, retain handler identity. Test self-removal, system addition, clear, throw and nested publish. No iterator errors, count=2, additions first run next tick. **Done:** `6a44ef6`.
- [x] **ENG-P1-003 conservative contact · P0 S · F05.** Physics2D/World.cpp Move adjusts snapped coordinates outward only when reconstructed edge overlaps. Test both axes/signs at fractional and large legal positions over 10,000 slides. No new penetration or drift, legitimate overlap rejected. **Done:** `be2eba6`.
- [x] **ENG-P1-004 one-way normals · P0 S · F05 after P1-003.** BoxCast filters after sweep for top entry, specify corner ties and platform motion. §10 diagonal dx=20, vertical fall lands, upward and explicit drop pass. Repeat at 30/60/144 Hz presentations. **Done:** `be2eba6`.
- [x] **ENG-P1-005 animation value semantics · P0 M · F06.** SpriteAnimation.hpp/.cpp rebind owned clips on copy/move preserving cursor or explicitly remove copying with migration example. Compute skipped loops from phase with checked counter. Test destruction, assignment, varying durations and huge finite deltas. Frame=1 in probe, no sanitizer findings. **Done:** `bb4f25e`.
- [x] **ENG-P1-006 zoom mapping · P1 S · F07.** Render2D/Camera2D.cpp use viewport scale times zoom, validate finite sizes. Compare center and corners to projected positions at 0.5, 1, 2 and fractional DPI in display-free test, error ≤0.5 framebuffer pixel. **Done:** `ddec435`.
- [x] **ENG-P1-007 context ownership · P1 M · F10.** Core/Application.cpp, Platform/Window.cpp, RenderDevice and sample startup use one window lease and rollback. Force exceptions before/after acquisitions and second-window creation. 100 cycles, no GL calls after teardown and zero live resources. **Done:** `87f24fe`.
- [x] **ENG-P1-008 tick input · P1 M · F11/F12.** Application::FrameLoop, InputSystem, ActionLatch, ActionRecording and PlatformerGame::OnWindowEvent preserve idle edges and record pause. Bound timing parameters and compute due ticks without repeated-decrement drift. Version replay if changed. Fake zero/many ticks, stall, minimized wake, focus and rebind. Each edge once and identical replay state. **Done:** `039967d` (engine), `dcf5083` (sample, replay version 2).
- [x] **ENG-P1-009 platformer continuity · P1 S · F11 after P0-002, P1-004.** CharacterController::Step retains buffered release intent. PlatformerGame resume derives denominator from level manifest. Tap apex below hold, second-level continue HUD equals uninterrupted total and older slot loads. **Done:** `dcf5083`.

### Phase 2 — reusable simulation and content contracts

All, after P0/P1 except the early cache repair. Keep static compatibility, no binary plugins. Exit with headless runner and independently installed consumer. Watch format and dependency leakage.

- [x] **ENG-P2-001 cache reuse · P1 M · F06b #8/#16.** Port D16 AssetManager::Shutdown generation retention separately, eligible immediately. Lookup before I/O, bound slot retention, validate owner. Test duplicate load with read counter, wrong type, release, held voice and reuse. One decode, stale handle rejected. **Done:** `e667d92` (pulled into milestone 1 per §20).
- [x] **ENG-P2-002 separate simulation · P1 L · A1 new.** `GameEngine::Simulation` owns fixed ticks and action data. The desktop `Application` uses the same scheduler and retains its aggregate target. The source and relocated SDK consumers run 10,000 ticks at each of three frame cadences with OpenGL and GLFW discovery disabled.
- [x] **ENG-P2-003 persistent identity · P1 M · A2 new after P2-002.** +Scene/Identity.hpp, SceneSerializer.cpp and +tests/contracts/migrations add stable IDs, references and template remapping. Read v1, reserve D12 v2, use v3 only for extended data. Deterministic resave, reject duplicates/cycles, preserve parents on reorder and reject future versions. **Done:** `b27d1e7`: bounded persistent IDs, `Identity`/`EntityRef` pools, transactional `RemapIdentities`, scene v3 parent/reference-by-ID decode and save, v1/v2 compatibility, and `MigrationContractTests` fixtures for save v1, scene v1/v2/v3 and input bindings v1.
- [ ] **ENG-P2-004 manifest · P1 M · A3 new after P2-001.** +Assets/Manifest.hpp and AssetManager::ResolveRoot accept product root, stable IDs and hashes. Disable development overrides in shipping. Invalidate exactly changed dependents. Test case collisions, traversal, symlink escape and missing required files from foreign working directory.

### Phase 3 — reliable 2D and 3D frames

After P2. T and all 3D categories. Independent sprite and importer reviews, shared GL state owner. No backend migration. D12 evaluation may proceed independently. Before integrating 3D, qualify a 2D-only A candidate using S1 and the 2D portions of P4, P5 and P9. These can run after P3-002, without waiting for the 3D tasks. Exit with S1/S2 rendering checks on both driver tiers. Watch state leakage.

- [x] **ENG-P3-001 GL state · P1 M · F10.** Render/IndexBuffer.cpp uploads via neutral binding, RenderDevice::Draw tracks enabled layout, Texture2D restores bindings. Test no VAO at upload, A/B/A layouts, target resize and failed shader. Zero debug errors, prior valid state retained. **Done:** `b170f66` (GL half of F10, pulled into milestone 1 per §20).
- [ ] **ENG-P3-002 sprite semantics · P1 M · #9 after P3-001.** SpriteBatch::End sorts transparent commands by layer/order/submission then batches adjacent compatible draws. Distinguish inherited blend from explicit override. Reverse texture allocation order. Identical overlap pixels and S1 draw budget. **Ordering implemented:** layer/order/submission, adjacent batches, and an overlap pixel regression. Blend inheritance now distinguishes omitted mode from explicit Alpha/None/Additive, with overlap pixel and adjacent resolved-mode regressions. A synthetic 5,000-visible-sprite, two-page draw budget regression expects 20 draws (≤80); full S1 gameplay/resource profiling on the reference hardware remains open.
- [ ] **ENG-P3-003 recut D12 import · P1 L · F15/A3.** Port GltfLoader, math and v2 hierarchy separately from gameplay. Apply P2-003 mapping, reject unsupported extensions and invalid TRS. Run old fixtures, tests/render3d/ImportTests.cpp and mutated corpus. Failed load retains prior model within ADR 0004 caps.
- [ ] **ENG-P3-004 forward pass · P1 L · D12 after P3-001 and P3-003.** Port Renderer3D opaque/alpha, depth, instancing, frustum, samplers and directional/local lighting. Preserve overlay state. Validate linear/sRGB chart, reversed winding, near-plane culling, transparency and 100 resizes with live counts back to baseline.
- [ ] **ENG-P3-005 scalable atmosphere · P1 M · D12/D17 after P3-004.** Shadow preset, sky, cheap fog, tone mapping and optional FXAA in Renderer3D. Measure feature deltas with timer queries. Lamp/shadow S6 goldens and S2 GPU budget pass with costly effects off. Default safely on missing optional features.

### Phase 4 — physics, sound and interaction

After P2, graphics integration after the applicable P3 pass. P4-003 can first validate M audio, then add D13 spatial checks. U/V/H/C share 3D. T shares input, sound and UI. No universal gameplay policies. Exit on S1/S2 scripted behavior and physical-device checks. Risk is competing transform writers.

- [ ] **ENG-P4-001 Jolt boundary · P1 L · D13/D16 A4.** Port cmake/JoltDependency.cmake, 98932fb barrier and Physics3D/World.cpp behind option. Validate entire SyncTransforms request before commit. Stress constraints, initial overlap, high-speed CCD, invalid bindings and 100 teardowns under TSan. No partial pose, leak or stalled barrier.
- [ ] **ENG-P4-002 controller and poses · P1 L · D13 after P4-001/P3-004.** Integrate capsule controller, SkeletalAnimation.cpp, palette and socket API. One motion authority per actor. Stair/slope/platform course at four frame schedules, interrupted blend, event wrap and shadow pose. Final pose within 1 cm of baseline, no duplicate events.
- [ ] **ENG-P4-003 audio lifecycle · P1 M · D13 A5.** AudioSystem.cpp, +Audio/StreamQueue.hpp and tests/audio. Bound streamed music and voices, recover device via null fallback. Test focus, bus mute, listener motion and 100 restarts. No callback waits, retired voices zero and audible left/right check.
- [ ] **ENG-P4-004 accessibility · P1 M · new.** UI/Canvas.cpp, UIRenderer.cpp and +UI/TextLayout.hpp bind string keys, licensed font atlas, focus, captions, reduced motion and scalable settings. At 100/150/200%, keyboard-only and gamepad-only completion, fallback glyph and long strings without clipped controls.
- [ ] **ENG-P4-005 interaction commands · P1 M · new after P4-002.** +Gameplay/Interaction.hpp and D15 LanternGame.cpp route ID-based use, timers, grab/release and triggers through simulation. Stale, duplicate, distant and occluded requests leave state unchanged. S2 puzzle and checkpoint replay match.

### Phase 5 — authoring that survives packaging

All. P2 for cooking, P3/P4 for editor and sample. No standalone general editor. Exit on an independent edit→cook→play→ship cycle, with stale cache and reload rollback covered.

- [ ] **ENG-P5-001 deterministic cook · P1 L · D16 A3.** Extend tools/AssetCooker/main.cpp and Assets/PackedArchive.cpp for dependency-sorted manifests, type limits, checksums and atomic target replacement. Reject invalid offsets and unknown versions. Two clean cooks match bytes. One failed cook preserves prior archive.
- [ ] **ENG-P5-002 staged authoring · P1 L · D15 F02–04 after P5-001.** Assets/HotReload.cpp WatchScene commits validated data once at tick boundary, rebind observers by ID. +tools/DevUI/History.cpp tracks reversible transform/component edits, play on a copy. 100 reloads, delete/undo/redo, malformed shader and scene retain last valid state. Saved scene reopens identically.
- [ ] **ENG-P5-003 external template · P1 M · new after P5-001.** Derive +templates/Game from tests/consumer, docs/getting-started.md, samples/Platformer2D and D15 Scene3D. Include project config, copy/cook rules and resource errors. Independent developer packages S1 and S2 outside engine root without core edits.
- [ ] **ENG-P5-004 optional script transaction · P3 M · D16 F16 after P5-002.** Gate LuaRuntime.cpp and cmake/LuaDependency.cmake. Queue commands per tick and discard on error, disable failing module and keep prior VM after invalid reload. Test instruction/memory limits and failed second action. No partial world writes or Lua link when disabled.

### Phase 6 — editable worlds and optional streaming

T required track, V/U optional. P2/P5-001, plus P4 for collision. No infinite resident world, no mandatory 3D terrain dependency for tiles. Exit T on S3, optional V on S4. Dirty eviction and stale workers are primary risks.

- [ ] **ENG-P6-001 worker admission · P1 L · D16 F13.** Jobs/JobSystem.cpp, Core/Log.cpp, AsyncAssetLoader.cpp and WorldStreamer::Update add try-submit, priority and bounded failure history. Separate worker log state, reject self-waits, account retired bytes. Queue capacity one, alternate camera teleports and cancel through shutdown under TSan. All requests settle or retry, no lost resident collision.
- [ ] **ENG-P6-002 durable chunk base · P1 M · A6 new after P6-001.** +World/ChunkKey.hpp and +World/DeltaStore.cpp define signed floor division, algorithm/seed/revision, base hash and atomic edit batches. Reorder jobs and restart after each transaction stage. Equal cell hashes, no torn edits or silent generator upgrade.
- [ ] **ENG-P6-003 TileLab backend · P1 L · new after P6-002/P3-002.** +Tiles/TileWorld.cpp, TilemapRenderer::Build/Draw and Physics2D/World.cpp support 32² pages, dirty subranges, visible draws, colliders and neighbor lighting. Add Tiled import adapter, parallax and particles in sample. S3 changes only touched pages plus halo and never collides with removed tiles.
- [ ] **ENG-P6-004 BlockLab storage · P2 L · new after P6-002.** +Voxels/Volume.cpp stores 32³ palette pages, bounded palette expansion, DDA ray against authoritative blocks and swept controller queries. Test negative axes, zero direction, inside start, corner ties and empty neighbors. Match brute-force oracle across 10,000 seeded rays.
- [ ] **ENG-P6-005 remeshing · P2 L · after P6-004/P3-004.** +Voxels/Mesher.cpp emits exposed faces with array texture/material keys and bounded sky/block-light updates. Snapshot border halos, dirty both sides, reject stale upload. Solid isolated cube yields six face directions and no interior faces. S4 seam oracle identical after edits. Enable greedy only after measured win.
- [ ] **ENG-P6-006 survival loop · P1 M for T, P2 V · new.** After P6-003 or P6-005 add +samples/TileLab/Inventory.cpp with optional BlockLab consumer. Game-owned drops, recipe table and bounded growth timer share one edit transaction. Full pack, cancelled craft, save interruption and restart conserve quantities and timer state.

### Phase 7 — prove atmosphere and urban simulation separately

H required after P4/P5. U optional after D16 streaming. Avoid city-scale populations and feature-driven post stacks. Exit on S6 and independently S5. Watch path invalidation, GPU headroom and persistence.

- [ ] **ENG-P7-001 perception/navigation · P1 M · D17 A4.** Extract Navigation/NavMesh.cpp and AI/BehaviorTree.cpp for small levels, keep Recast optional. +Gameplay/Perception.hpp budgets line-of-sight and sound queries. Close doors mid-path and remove a goal. No stale route, detection matches fixture and AI meets §17.
- [ ] **ENG-P7-002 SignalHouse · P1 L · new after P7-001/P3-005.** +samples/SignalHouse adds first-person look, door/prop use, patrol/investigate, scripted trigger and checkpoint with cues. Replay S6 at four render cadences. No double encounter, persist doors and restore audio on transition.
- [ ] **ENG-P7-003 district simulation · P2 L · D17 after P7-001/P6-001.** Port Physics3D::AddVehicle and Navigation/TileStreamer, keep Traffic policies in samples/OpenWorld. Validate seat ownership and exit sweeps, park across unload, invalidate nav during rebase. S5 traversal never exits inside geometry or duplicates a car.
- [ ] **ENG-P7-004 city proof · P2 M · F14 after P7-003/P6-002.** SandboxGame.cpp and OpenWorld/main.cpp add map, one delivery event, durable parked car and traffic LOD. Log raw wall, CPU and GPU with/without driver hint. S5 and §17 must pass before C claim. Expensive effects default off.

### Phase 8 — private co-op extension

C after P2/P4 and S6. No public accounts or voice. Separate transport from authority tests. Exit on S7 adverse-network and recovery suite. Security and divergent state are independent release risks.

- [ ] **ENG-P8-001 protocol and session · P2 L · A7 new.** +Net/Session.cpp and +Net/Codec.cpp wrap trial transport, versioned handshake, channel limits and timeouts. Headless loopback and fake transport. Reject incompatible, overlong, malformed and unauthenticated messages before game allocation. No offline dependency.
- [ ] **ENG-P8-002 authority · P2 M · after P8-001.** +Net/Authority.cpp and SignalHouse commands enforce §14 ownership, rate and range, monotonic operations, host AI and durable outcomes. Four simultaneous pickup requests produce one winner. Retry and disconnect do not duplicate.
- [ ] **ENG-P8-003 replication · P2 L · after P8-002.** +Net/Snapshot.cpp encodes interest sets, incarnation-aware spawn/despawn, bounded deltas and interpolation. Reorder/drop snapshots, reuse slots and cross rooms. No ghost actors, convergence and bandwidth meet §17.
- [ ] **ENG-P8-004 recovery · P2 M · after P8-003.** +Net/Resume.cpp and +tests/contracts/SessionLab stage late joins, lease expiry, reconnect, host shutdown and checkpoints. Repeat S7 20 times. Durable digest agrees, invalid resume rejected and queues drain.
- [ ] **ENG-P8-005 replicated edits · P3 L · after P8-004/P6-002.** +Net/ChunkChannel.cpp sends subscribed baselines and ordered deltas with expected revision. Rate-limit bulk transfer. Race two edits, miss a revision, reconnect and compare S3/S4 hashes. One accepted revision and no duplicate drops.

### Phase 9 — release evidence

All declared categories. Instrumentation starts at P2. Release after required S1/S2/S3/S6, optional tracks independently. No new features. Exit by §19, with drift and nonreproducibility as main risks.

- [ ] **ENG-P9-001 performance ledger · P1 M · F14/D15.** Core/Profiler.cpp, Render/GpuTimer.cpp and +benchmarks/RunScenes.py correlate frame IDs, percentiles, resources and scene complexity. CI checks complete nonempty traces and §17 budgets. Re-run each regression with feature toggles before optimizing.
- [ ] **ENG-P9-002 reliability · P1 L · F01–16 after P9-001.** +tests/contracts/FaultLab and .github/workflows/ci.yml automate §17 corpora, allocation faults, sanitizers, OS soaks and crash diagnostics. All supported builds pass, no unexplained leaks, warnings or critical findings.
- [ ] **ENG-P9-003 artifact parity · P1 M · F17 after the applicable P5-003 template.** *Partly done in milestone 1 (`69ca2b5`): archives are byte-reproducible from the same staged files and carry a per-file manifest checked by `--verify`; independent-rebuild comparison, bill of materials and the clean foreign-path check remain.* scripts/package_platformer.py and D15 scripts/package_sample.py normalize archive timestamps, permissions, paths and compression metadata, emit bill of materials and hashes. Require repeatable archives from same input, then compare independent rebuild manifests. Verify from clean foreign path with no development dependencies.
- [ ] **ENG-P9-004 candidate review · P1 M · F15 after P9-002/003.** docs/release.md, CHANGELOG.md and THIRD_PARTY.md link frozen evidence, exceptions, upgrade and rollback. Independent install, old-save and tutorial checks on every declared OS. No version promotion unless §19 signed off.

## 16 Reference games

All samples build against installed targets on §3 desktop profiles, original or redistribution-cleared fixtures only, with source, license and attribution in the content manifest. Automated scripts use tick commands plus actual keyboard/mouse and controller walkthroughs on release machines. Use §17 workloads of the same ID. A script must reach the expected end, validate the stated state at intermediate checkpoints, unload to baseline and repeat from an installed package.

|ID and project|Route and authoring|Functional gate and limit of proof|
|---|---|---|
|S1 Lumen Leap|Use samples/Platformer2D, Tiled JSON, atlas, animated player, UI and WAV/OGG. Rebind jump, traverse both levels, pause/focus, save and continue.|Same final tick hash at 30/60/144/1000 scheduled FPS within one build, correct coin totals and zero live level resources. Manually check text, mix and input. No editable-world inference.|
|S2 Lantern Yard|D15 Scene3D. Export a GLB from Blender, move a crate to pressure plate, open gate, collect three lanterns, resize during traversal, resume.|Gate opens once, restored objects within 1 cm, character grounded, HUD aligned and correct shadow/material references. Verify camera clipping manually. No open-world claim.|
|S3 TileLab|Original 2D greenhouse. Import a Tiled palette, seed 42, cross origin and page edges, mine, plant, craft and return. Mouse pick at 2× zoom and controller cursor.|10,000 edits including negative coordinates. Restart after forced failed save. Same committed world and inventory hash, no stale collision. Inspect parallax and pixel seams. No limitless fluid simulation.|
|S4 BlockLab|Original quarry, cooked block materials, seed 42 and two generator versions. Walk, select, remove and replace at six boundaries, leave and revisit.|10,000 rays and 1,000 edits match reference cells. No interior duplicate faces, ghost solids or lost deltas after restart. Inspect seams under light. No persistent online economy.|
|S5 OpenWorld district|D17 town plus outer traversal. Third-person walk, enter, drive, attempt blocked exit, park, follow map, deliver and reload. Cooked cells/nav and original props.|Three laps, rebase and reload. Zero orphan bodies, blocked exit denied, one parked vehicle and one completed delivery. Human off-route test required. No full-city density claim.|
|S6 SignalHouse|Three original rooms, two GLB props, hinged door, spatial cues, lit corridor and one searching actor. Use lamp, hide, trigger alarm, transition, resume.|Closed door blocks perception, sound triggers investigation, checkpoint preserves item/door and single alarm. Check cues with audio off, remapped controls, reduced motion and repeated reload. No narrative toolkit claim.|
|S7 SignalHouse co-op|Same assets on mixed OS clients and Linux headless host. Direct join, race item, operate door, lose connectivity during pursuit, late join, reconnect, host exit.|One item owner, server AI and doors agree, resume and denial checks pass §17. Host loss returns safely to menu. Optional P8-005 repeats S3/S4 simultaneous edits. No public-service or competitive guarantee.|

## 17 Quality strategy

### Proposed budgets, not measurements

Freeze exact drivers, OS builds, power plan and CPU/GPU model before comparing. **B** baseline Ryzen 5 3600, GTX 1650 4 GiB, 16 GiB RAM, SATA SSD. **R** recommended Ryzen 5 5600, RTX 3060 12 GiB, 32 GiB RAM, NVMe. Both x86-64 desktops, pending availability and owner agreement. These provide a modest discrete baseline and headroom for capture. They do not qualify integrated GPUs. Retain UHD 620 as a scalability experiment.

Common method for every client row: packaged Release, no sanitizers, fixed content hash, 1920×1080, 60 Hz simulation, vsync off, 60 s warm-up then three 10-minute loops per machine and OS. Nearest-rank percentiles per run from steady clock frame intervals, owner scopes and delayed GPU timestamps tied to frame IDs. No discarding preempted frames. Log vsync-on separately. Both profiles must sustain ≥60 frames/s averaged over each loop, median interval ≤16.67 ms, p95 ≤18 ms, p99 ≤25 ms, no interactive frame >50 ms. **S2 additionally retains B7 p99 ≤16.6 ms**, subject to explicit change control. R also targets p99 ≤16.6 ms for required offline scenes. CPU owner p95 ≤10 ms and GPU p95 ≤14 ms overlap, never sum them. Measure fixed simulation separately. No quality changes mid-test.

|Route and fixed workload|Proposed pass limits per run on B and R|
|---|---|
|S1 stress variant, 2 atlas pages, 5,000 visible sprites, 300 moving colliders, 100 animated, 32 voices|≤80 draws excluding debug, physics p95 ≤3 ms/tick, peak RSS/VRAM ≤1 GiB/512 MiB|
|S2 and S6, 250k visible triangles, 300 mesh instances, 50 dynamic props, 8 skinned actors, 1 shadow sun or spot, 8 local lights, 8 perception agents|≤350 draws including shadow, physics p95 ≤3 ms/tick, AI ≤1 ms p95/tick, RSS/VRAM ≤2/1.5 GiB|
|S3, 32² tiles/page, up to 12×8 visible pages, 256 resident, 100 actors, 30 edits/s in bursts|≤140 draws, ≤4 page uploads/frame, collision commit by next tick, visible update ≤2 frames p95, RSS/VRAM ≤1.5/1 GiB|
|S4, 32³ blocks/page, up to 9×9×3 resident, 20 edits/s, 16 entities|≤300 terrain draws, remesh-to-visible p95 ≤100 ms, no stale hits, RSS/VRAM ≤3/2 GiB|
|S5, 32 m cells, 4.1 km route, 48 pedestrians, 12 traffic vehicles and player, 64 near cells loaded target|AI/navigation p95 ≤2 ms/tick, physics ≤4 ms p95, RSS/VRAM ≤3/2 GiB. Also replay original D17 residency config with 128 MiB streamed payload and ≤2 ms owner work per frame. Report wall overruns separately.|
|S7, S6 plus four players, 32 live items, 12 doors and 4 AI, host on B and R|30 Hz server updates with two fixed steps, 15 snapshots/s, p99 host update ≤20 ms including both steps. Average per peer ≤128 kbit/s downstream and ≤48 upstream over each minute excluding bounded join. Client frame and memory limits as S6.|

- Measure peak RSS from OS and per-process VRAM via driver tools, compare allocator counters and upload bytes. Missing counters mark a gate unknown. Five cold launches after fresh restart and five warm launches per profile, input-ready ≤5 s cold/2 s warm for S1–3/S6, ≤10/5 for S4/S5. Record disk read-to-ready p95 ≤100 ms per normal cell, aggregate owner streaming p99 ≤2 ms, zero movement through missing collision. Compare active/retired jobs versus bytes, resident vs staging, and queue wait vs decode vs driver time.
- S7 use deterministic emulator traces for 0/60/120 ms RTT, ±20 ms jitter, 0/1/3% loss, 1% reorder, 5 s outage and version mismatch. 20 ten-minute sessions per profile, including full and half occupancy. Snapshot buffer initially 120 ms. Per-peer pending data ≤1 MiB, initial baseline ≤512 KiB, throttle bulk to 1 Mbit/s. Restore durable digest ≤2 s after last required packet, late join ≤10 s. Zero duplicate commits, invalid ownership or unbounded growth. Measure correction histogram before adding prediction.
- Two-hour Release loop each claimed sample on both machines plus overnight eight-hour mixed transition test on R. Compare equivalent checkpoints after warm-up. No crash, orphan body, handle, lost committed edit or voice. No positive live-object trend, final-hour RSS drift ≤5% and always below peak cap. Investigate retained pages separately. Fail missing samples, timeout, unexpected skip and incomplete traces.

### Verification and safety

Per PR run warnings-as-errors for authored code, formatting per contribution pin, header isolation, Debug/Release unit and installed consumers, regression fixtures and affected graphics on GL CI. Nightly run ASan/UBSan plus explicit float-to-int checks, leak detection, separate TSan on worker/audio teardown and supported toolchains. Record suppressions with owner, justification and expiry, never waive an unexplained crash. Compare image references at fixed resolution and seed, exact CPU values, ≤2/255 per channel on 99.9% of stable GPU pixels, predeclared masks for edge variations, independent visual review on baseline change.

Fuzz isolated JSON, binding, image, audio, archive, glTF, scene, replay, save and eventual message decoders with small valid seeds and boundary/truncation mutations. Run 60 s smoke per changed parser and 30 min nightly per target, process memory/time limits and no external writes. Preserve minimized failures. Validate depth, sizes, total decoded bytes, ranges, decompression ratio, IDs and content before allocation or dispatch. Reject archive escapes and colliding normalized names. Never load community scripts or native extensions as ordinary assets. FNV detects accidental changes only. Keep external content outside trusted packs until validated in an isolated cooker. Test cancellation, disk-full, directory-sync failure, missing dependencies, close during upload and device reset. Crash bundles contain build ID, symbol lookup, subsystem, recent timings and redacted logs, no raw saves, tokens or unapproved uploads.

## 18 Delivery

1. A new game owns its CMake project, manifest, source, assets, tests, settings defaults and private save namespace. Start from +templates/Game, choose components, use find_package and link the aggregate during migration. Build and run from a path containing spaces, move the installation, then repeat without checkout or development environment variables.
2. Designers export Blender GLB and Tiled JSON, validate supported fields, author stable-ID templates and bind interactions by data. Cooker reports source path, field and corrective action. The MVP inspector needs hierarchy, property edit, viewport, transform handles, asset lookup, collision/light overlays, play/stop, reversible edits and log/timing views. Keep voxel brush and tile tools in their projects. No editor link in shipping or server. Publish quick starts, ownership and invalidation tables, unit conventions, format examples, performance capture instructions and migration notes.
3. Release from immutable reviewed SHA, pinned runner image and compiler, vendored notices and hash-locked dependency mirror. Restore without network after initial pin acquisition. Generate dependency and asset bill of materials including hashes, upstream URLs, local patches, licenses and redistribution evidence. Compare advisories and upstream patch notes on pin changes and before tags. Scan history for secrets privately, retain only redacted evidence. Inspect runtime dependency resolution with OS tools on clean images and preserve symbols separately.
4. MIT project license, inventory `THIRD_PARTY.md:54–86` includes GLFW zlib-style, glad generated licensing plus Khronos headers, stb, picojson BSD-2, font8x8, miniaudio and patched stb_vorbis. Match actual shipping bytes to notices. The staged package includes stb-LICENSE with the same 2017 author attribution as the Vorbis MIT block. Make that mapping explicit. Validate rights for each font, sound, texture, fixture and imported model, including D12–17 samples. Generated test tones do not establish rights for all music. Audit copied shared libraries, compiler runtimes and patch marking separately. No legal clearance implied.
5. **F17 Medium P1 High, M packaging.** `scripts/package_platformer.py:89–116,129–142` stages a local GLFW library and uses standard archive writers without normalized metadata. Two runs with the same Release binary produced identical staged files (diff 0) but different SHA-256, e0347dfa… and 2750bb24…. Both --verify runs exited 77 before launch without a display. Metadata is the likely cause, not isolated further. P9-003 compares per-file manifests and normalized archive bytes separately. Fail on unresolved dependencies and missing notices even when graphics skip.
6. Retain 0.x breaking changes with notes, freeze v1 source contract per minor and document static rebuild requirements. Produce RC archives, checksums, signed provenance, known limitations and previous known-good artifacts. Test rollback on copies of saves. Older binaries must reject newer saves gracefully. Annotated tags from main only after evidence review, never repurpose published tags.

## 19 Gates

For the proposed v1, each unchecked row blocks its applicable claim. Existing A/B/C evidence remains required unless an explicit scope decision revises it. A waiver must name owner, removed feature or platform, rationale, user impact and retest date. No waiver for known critical data loss. Use actual release SHA and attach immutable logs and machine profiles.

- [ ] **Build owner · A1–3.** Two clean builds, source archive and relocated consumer for every supported configuration, zero unexpected skips/warnings, real GL plus software images. Partial Linux only. P0-001/006, P2-002, P9-003.
- [ ] **Maintainer · A15/B9.** No critical or in-scope blocking High findings, no unexplained review leads and executed green required checks on exact base/head. Apply 24-hour final-push cooling and documented review per CONTRIBUTING. Failed. P0-007, P9-002/004.
- [ ] **Core · A4–6.** §10 probes, 100 init/throw/shutdown and scene cycles, clean counters, stable playback and input on physical devices. Failed. P0-002–005, P1-001–009, P2-001/003.
- [ ] **Content/security · A6–7/B5.** Fault matrix, migrations, missing assets, containment, fuzz corpus, static analysis and sanitizer jobs pass. Failed/unknown. P0-002–005, P5-001, P9-002.
- [ ] **Game teams · A8/B2–6.** Packaged S1/S2/S3/S6 complete §16 automated and human checks including accessibility and physical audio on declared OSes. Partial scripted runs only. P3, P4, P6-003/006, P7-002.
- [ ] **Performance · A9–10/B7.** Raw traces, budgets, two-hour and overnight runs meet §17 without lost data or retained resources. Unknown here. P9-001/002.
- [ ] **Tools · A13/B8.** Independent author completes both workflows and one content revision without core edits. Undo/reload and zero shipping editor symbols verified. Open. P5-002/003.
- [ ] **Release · A11–12/A14/B9.** Verified manifests, attribution, history scan, crash diagnostics, deployment, rollback, API docs and signed known limits. Partial. P9-002–004.
- [ ] **Optional world owners.** Add S4 for voxel and S5 plus full C1–7 for urban. Include stream timing, memory, TSan, agents, physics and world recovery. Open, excluded from initial v1. P6-004/005, P7-003/004.
- [ ] **Optional online owner.** Add S7, malformed protocol, identity, authority, reconnect and §17 impaired runs before any network claim. Missing. P8-001–005 as applicable.

## 20 Effort and priorities

First queue in order of risk and independence. **P0-002** save recovery, **P0-003** typed JSON, **P0-004** transactional load, **P1-001** entity domains, **P1-002** dispatch, **P1-003** contact rounding, **P1-004** one-way faces, **P1-005** animation, **P0-001** Fedora, **P0-006** runner restoration. Start the last two immediately alongside the first if capacity allows. Before declaring a milestone also complete F08, asset generation, timing and GL lifecycle work. Freeze new feature accumulation until this recovery candidate is repeatable.

Planning ranges in engineer-days for one experienced full-time generalist plus part-time art/QA and access to test machines. Includes integration uncertainty beyond PR coding. Two engineers can overlap independent tasks, not shorten all dependencies by half. At 15 focused engineering days per person-month the core v1 path is approximately 18–37 person-months, excluding commercial content, hardware procurement, service operations and waits for external review.

|Milestone|Incremental days|Main uncertainty|
|---|---:|---|
|P0–1 recovery|45–90|CI access, driver and save defects|
|P2–3 preview|65–125|restack, API breakage, GL parity|
|P4–5 workflows|65–130|controller, UI, platform audio, tooling|
|P6 tile and P7 horror alpha|50–105|editing and author iteration|
|P9 beta through v1|45–100|driver regressions, migration and packaging|
|Optional voxel / urban / private co-op|35–80 / 45–110 / 75–170|content complexity, streaming, reconciliation and trust|

Outstanding owner decisions: ratify the OS/support matrix including macOS or preserve original A in full, nominate B/R and quality defaults, approve CI capacity, choose save lifetime beyond 1.x, decide whether to fund Lua authoring, larger worlds or direct co-op first. Defaults are §3. If capacity is limited, ship a separately labeled 2D release after original Gate A and S1, without claiming the combined v1.

> **Decided 2026-12-14 ([ADR 0012](../docs/adr/0012-support-matrix-ci-and-save-compatibility.md)).** Support matrix: Linux and Windows 11 x64; macOS unsupported for now (no CI job, package or gate claim), which narrows Gate A to Linux and Windows. Reference machines: one Linux (the maintainer's Fedora 43 laptop, integrated GPU, so 3D budgets still need a discrete-GPU B/R-class machine) and one Windows 11 x64 machine. CI capacity: `scripts/ci_local.py` runs the workflow's jobs locally and is the gate of record until hosted runners return (billing restored or repository public). Saves: format v1 is the first supported format; every 1.x release loads every 1.x save, 2.x loads the final 1.x format, newer saves are rejected without writing, and each supported version keeps a fixture (ENG-P2-003). Still open: quality defaults, Lua funding, and whether larger worlds or co-op come first. Largest technical risks are silent state corruption, dependency coupling, GPU variance and expanding samples faster than QA capacity.

## 21 Evidence index

### Snapshot and history

Full tips below. Earlier changes include [#1](https://github.com/NovrusShehaj/2D-3D-GameEngine/pull/1) baseline 06d110e, [#2](https://github.com/NovrusShehaj/2D-3D-GameEngine/pull/2) CI 99483ed, [#3](https://github.com/NovrusShehaj/2D-3D-GameEngine/pull/3) licensing 8524825, [#4](https://github.com/NovrusShehaj/2D-3D-GameEngine/pull/4) diagnostics 200ba0f, [#5](https://github.com/NovrusShehaj/2D-3D-GameEngine/pull/5) timing cdac984. #2 landed after #4.

|Merged PR|Implementation or head → merge|Carry-forward checks from code and historical reviews|
|---|---|---|
|[#6](https://github.com/NovrusShehaj/2D-3D-GameEngine/pull/6)|62f77b7 → 234fcb3|GLFW lifetime, platform change and wake edges|
|[#7](https://github.com/NovrusShehaj/2D-3D-GameEngine/pull/7)|2067214 → 9b5715d|VAO, attribute reset, viewport cache and sampler binding|
|[#8](https://github.com/NovrusShehaj/2D-3D-GameEngine/pull/8)|c67c060 → a96c1f6|cache-before-decode, slot reuse, JSON bounds, PNG scratch|
|[#9](https://github.com/NovrusShehaj/2D-3D-GameEngine/pull/9)|a1532be → 70ab912|zoom, default tint/blend, extra tilesets and empty arrays|
|[#10](https://github.com/NovrusShehaj/2D-3D-GameEngine/pull/10)|4d19c18 → 451aa73|Clear, bus state, mutation, empty entities, lookup complexity|
|[#11](https://github.com/NovrusShehaj/2D-3D-GameEngine/pull/11)|34662e4, e4c51f8 → da235cf|contact rounding (two similar reports), one-way, buffered jump|
|[#14](https://github.com/NovrusShehaj/2D-3D-GameEngine/pull/14)|c85deba, cd7fd9e, 3988648 → 1633047|clip alias, loop phase, malformed bindings, backup, focus replay and HUD|

D12 a209751/eb39754 importer and lighting. D13 307f7c8/e6bf7c7 dependency and runtime. D15 950f4bb/44a2a42 tools and game. D16 9428a75/98932fb/4ed8d67/6db77ee Lua, barrier, implementation and audio cap. D17 bc0e32d/fb2cf98/b4cef73/bbe9166 plus follow-ups 8155f15 through 2214e05 for cancellation, residency, timing and CSV.

```text
7c376145ae78d16c4b908c715aa26e5de4a7bba7 feat/production-readiness-p05-platform
9ee66b1c9e1e4a668c377b100a770ee306e3f323 feat/production-readiness-p06-render-core
9caa0977ca14ae5568cccf18962adbcd767d89d6 feat/production-readiness-p07-assets
7f24a2dfcfc867bc8956a6d29644451e51613336 feat/production-readiness-p08-render2d
f0b079609d497f2c00e92e507d56ee735543624c feat/production-readiness-p09-scene
b0e388a7824c3fa7f896d23df9709d353442984f feat/production-readiness-p10-p11-physics-audio
780a08e5d39158e277cb6811d5850a8ba8a0f30e feat/production-readiness-p12-p13-gameplay-slice
fa2fb03e57baf3a4dffb7bd2aade147348f4ef92 feat/production-readiness-p14-p15-render3d-lighting
660af830fbff83b53e7f03e0db4a6a43182c8922 feat/production-readiness-p16-p17-physics-animation
8338164e072e892e109bc2ccc54911173c702a61 feat/production-readiness-p18-p19-slice3d-devtools
8317d2584cdf5012c58256c3a6247f9ac979e6f2 feat/production-readiness-p20-p22-jobs-scripting-streaming
c7b4c9bd979da25d451de7f596337ea4531e0a18 feat/production-readiness-p23-p25-sandbox-gate-c
163304710d8dd42333ab2dcee152388a58dbcdda main
```

### Comparison record

The following are exact API base and head object IDs. Use the live main comparison as well for #12.

```text
#17 8317d2584cdf5012c58256c3a6247f9ac979e6f2 ... c7b4c9bd979da25d451de7f596337ea4531e0a18
#16 8338164e072e892e109bc2ccc54911173c702a61 ... 8317d2584cdf5012c58256c3a6247f9ac979e6f2
#15 660af830fbff83b53e7f03e0db4a6a43182c8922 ... 8338164e072e892e109bc2ccc54911173c702a61
#13 fa2fb03e57baf3a4dffb7bd2aade147348f4ef92 ... 660af830fbff83b53e7f03e0db4a6a43182c8922
#12 71e9c2fb58b12494740ee29b807bb6be4b7047fa ... fa2fb03e57baf3a4dffb7bd2aade147348f4ef92
```

### Reproduction commands

Normalized paths for rerun. Use a new temporary directory each time. Redirection and progress printing omitted. GitHub commands require authorized access. No logs committed.

```sh
git rev-parse --show-toplevel HEAD
git status --short --branch
git remote -v
git branch -avv
git for-each-ref --format='%(refname:short) %(objectname) %(committerdate:short)' refs/remotes
git log --all --graph --format='%h %s'
git ls-files
git rev-list --left-right --count main...fa2fb03
git merge-base --all main fa2fb03
git merge-tree --trivial-merge c85deba main fa2fb03
git diff c85deba...fa2fb03 -- src include samples tests
# Repeat against each recorded base and head in section 5.
gh repo view --json nameWithOwner,visibility,defaultBranchRef,url
for resource in branches issues pulls; do
  gh api --paginate "repos/{owner}/{repo}/$resource?state=all&per_page=100" --slurp
done
gh api --paginate 'repos/{owner}/{repo}/pulls/comments?per_page=100' --slurp
gh api --paginate 'repos/{owner}/{repo}/issues/18/comments?per_page=100' --slurp
gh api 'repos/{owner}/{repo}/issues/18/timeline' --paginate --jq '.[]|[.event,.source.issue.number]'
for n in 12 13 15 16 17; do
  gh pr view "$n" --json number,baseRefOid,headRefOid,mergeable,mergeStateStatus,reviewDecision,reviews,comments,statusCheckRollup,closingIssuesReferences
done
```

```sh
D=$(mktemp -d)
mkdir "$D/tmp"
export TMPDIR="$D/tmp"
for pair in main:1633047 r12:fa2fb03 r13:660af83 r15:8338164 r16:8317d25 tip:c7b4c9b; do
  mkdir "$D/${pair%:*}"
  git archive "${pair#*:}" | tar x -C "$D/${pair%:*}"
done
cd "$D/main"
cmake --preset release -G Ninja -B "$D/release" -DENGINE_BUILD_BENCHMARKS=ON
cmake --build "$D/release" -j3
LIBGL_ALWAYS_SOFTWARE=1 xvfb-run -a ctest --test-dir "$D/release" --no-tests=error --output-on-failure --timeout 120
cmake --preset sanitize -G Ninja -B "$D/asan"
cmake --build "$D/asan" -j3
UBSAN_OPTIONS=halt_on_error=1 ctest --test-dir "$D/asan" -L unit --output-on-failure
cd "$D"
unset WAYLAND_DISPLAY
export XDG_SESSION_TYPE=x11 LIBGL_ALWAYS_SOFTWARE=1
xvfb-run -a ./release/Sandbox --frames 120 --metrics
xvfb-run -a ctest --test-dir release --output-on-failure --no-tests=error --timeout 120
cmake --install release --prefix "$D/inst"
cmake -G Ninja -S main/tests/consumer -B consumer -DCMAKE_PREFIX_PATH="$D/inst"
cmake --build consumer && ./consumer/consumer
./release/FoundationBench
./release/Physics2DBench
for f in Scene/Scene Gameplay/SaveGame Physics2D/World Animation/SpriteAnimation; do
  clang++ --analyze -std=c++17 -Imain/include -Xanalyzer -analyzer-output=text "main/src/Engine/$f.cpp"
done
for n in one two; do
  env -u DISPLAY -u WAYLAND_DISPLAY python3 main/scripts/package_platformer.py --build-dir release --out "$n" --verify
done
diff -qr one/*/ two/*/
```

```sh
# From the temporary directory. D17 obtains Jolt and Recast using CMake pins.
cmake -G Ninja -S r12 -B b12 -DCMAKE_BUILD_TYPE=Release
cmake --build b12 -j3 && ctest --test-dir b12 -L unit --output-on-failure
cmake -G Ninja -S tip -B tbuild -DCMAKE_BUILD_TYPE=Release
cmake --build tbuild -j3 && ctest --test-dir tbuild -L unit --timeout 150 --output-on-failure
cmake --install tbuild --prefix "$D/itip"
cmake -G Ninja -S tip/tests/consumer -B ctip -DCMAKE_PREFIX_PATH="$D/itip"
cmake --build ctip && ./ctip/consumer
for n in 13 15 16; do
  cmake -G Ninja -S "r$n" -B "b$n" -DCMAKE_BUILD_TYPE=Release -DFETCHCONTENT_SOURCE_DIR_JOLT="$D/tbuild/_deps/jolt-src"
  cmake --build "b$n" -j3 && ctest --test-dir "b$n" -L unit --timeout 150 --output-on-failure
done
```

### Disposable probe sources

Run only in the scratch directory with the above archives. The save test intentionally corrupts its own slot.json. These observations reproduce existing failures. Convert to assertions against expected behavior for the proposed PRs.

**probe.cpp**

```cpp
#include <Engine/Scene/SceneSerializer.hpp>
#include <Engine/Gameplay/SaveGame.hpp>
#include "Engine/Testing/TestSeams.hpp"
#include <fstream>
#include <iostream>
int main(){
 Engine::Scene::Scene s; auto old=s.CreateEntity(); s.Clear(); auto next=s.CreateEntity();
 std::cout<<"alias="<<(old==next)<<" live="<<s.IsAlive(old)<<"\n";
 std::string err;
 std::cout<<"bad scene accepted="<< Engine::Scene::SceneSerializer::Load(R"({"format":"GameEngine.Scene","version":1,"entities":false})",s,err)<<" count="<<s.GetEntityCount()<<"\n";
 using namespace Engine::Gameplay;
 SaveData a,b; a.SetInt("n",1); b.SetInt("n",2);
 auto p="slot.json"; std::cout<<SaveFile::Write(p,a,err)<<SaveFile::Write(p,b,err);
 std::ofstream(p)<<"broken";
 SaveData c; std::cout<<" recovery="<<SaveFile::Read(p,c).fromBackup;
 Engine::Testing::FailNextAtomicWrite(1,true);
 std::cout<<" write="<<SaveFile::Write(p,c,err)<<" recoverable="<<SaveFile::Read(p,c).Ok()<<"\n";
}
```

**more.cpp**

```cpp
#include <Engine/Animation/SpriteAnimation.hpp>
#include <Engine/Assets/AssetManager.hpp>
#include <Engine/Physics2D/World.hpp>
#include <Engine/Scene/SceneSerializer.hpp>
#include <iostream>
using namespace Engine;
int main(){
 Physics2D::World w; auto a=w.Add({{0,-20,10,10}}); w.Add({{0,0.1f,100,10}});
 w.Move(a,{0,20}); try{w.Move(a,{1,0});}catch(std::exception&e){std::cout<<e.what()<<"\n";}
 Physics2D::World q; auto m=q.Add({{0,0,10,10}}); Physics2D::Collider b{{20,20,10,10}}; b.oneWay=true;q.Add(b);std::cout<<"dx="<<q.Move(m,{20,30}).displacement.x<<"\n";
 Animation::AnimationClip clip{"c",{{{},1},{{},1}},true};
 Animation::AnimationStateMachine f;f.Start(f.AddState("s",clip));auto g=f;
 std::cout<<"clip alias="<<(f.GetAnimator().GetClip()==g.GetAnimator().GetClip())<<"\n";
 Animation::SpriteAnimator x;x.Play(&clip);x.Update(1);x.Update(10);std::cout<<"frame="<<x.GetFrameIndex()<<"\n";
 Assets::AssetManager am(nullptr,"main");auto h=am.Load<Assets::TextAsset>("README.md"); am.Shutdown();am.Load<Assets::TextAsset>("LICENSE");std::cout<<"old alias="<<(am.Get(h)!=nullptr)<<"\n";
 Scene::Scene s;s.CreateEntity();std::string json,err; Scene::SceneSerializer::Save(s,json,err);std::cout<<"round="<<Scene::SceneSerializer::Load(json,s,err)<<" count="<<s.GetEntityCount()<<"\n";
}
```

**cam.cpp**

```cpp
#include <Engine/Render2D/Camera2D.hpp>
#include <Engine/Scene/Scene.hpp>
#include <iostream>
int main(){
 Engine::Render2D::Camera2D c;c.SetZoom(2);auto v=c.WorldToScreen(c.GetPosition());std::cout<<v.x<<" "<<v.y<<"\n";
 Engine::Scene::EventBus bus;int n=0;
 bus.Subscribe<int>([i=0,&n](const int&)mutable{n=++i;});bus.Publish(1);bus.Publish(1);std::cout<<"calls="<<n<<"\n";
}
```

```sh
# Run in the new temporary directory. Place the three snippets above in matching .cpp files.
for p in probe more cam; do
  g++ -std=c++17 -Imain/include -Imain/src "$p.cpp" release/CMakeFiles/EngineTests.dir/src/Engine/Testing/TestSeams.cpp.o release/libEngine.a -lglfw -lGL -pthread -ldl -o "$p" && "./$p"
  g++ -std=c++17 -Itip/include -Itip/src "$p.cpp" tbuild/CMakeFiles/EngineTests.dir/src/Engine/Testing/TestSeams.cpp.o tbuild/libEngine.a tbuild/_deps/jolt-build/libJolt.a -lglfw -lGL -pthread -ldl -o "$p-tip" && "./$p-tip"
done
```

### Research and remaining scope

Sources accessed Dec 14, 2026. §13 carries clickable primary references and decisions. A1 uses CMake exports and GLFW guidance. A2 compares EnTT. A3 uses Khronos and Tiled specifications. A4 uses Jolt, Box2D and Recast project/release records. A5 uses miniaudio releases and Lua license/bug records. A6 uses SQLite’s atomic-commit design and the 0fps meshing comparison. A7 uses Valve releases/build guidance and Fiedler on interpolation. A8 uses Clang sanitizer guidance and the D15 pin record. No new dependency was installed into the project.

- [ ] Recheck branch protection, billing and runner diagnostics with the maintainer. Requery #18 cross-reference context if needed. Historical PR reviews were used selectively. No issue or open draft was skipped. No remote merge-tree build or independent verification of every prior CI attachment.
- [ ] Run GL tests and packaged replays on supported drivers, DevUI on/off, Windows/macOS matrix, audio/controller/DPI walkthrough, GCC and Clang sanitizer reruns with leak access, TSan and long soaks. Validate fresh Fedora without the static archive.
- [ ] Verify content chain of title, complete dependency/advisory scan and source archive restoration. No exhaustive third-party code review or untrusted-mod certification. Reproduce probes on restacked heads. No network, editable voxel or full-game performance evidence establishes a production claim.
