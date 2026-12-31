# 2D/3D Game Engine — Production Readiness Master Roadmap

> **Superseded for planning (updated 2026-12-24).** The current audit and
> engineering roadmap is [`ENGINE_PRODUCTION_READINESS_AUDIT_AND_ROADMAP.md`](ENGINE_PRODUCTION_READINESS_AUDIT_AND_ROADMAP.md);
> its milestone 1 (Phase 0-1 stabilization and Gate A candidate) is recorded in
> [`../docs/release.md`](../docs/release.md) with evidence in
> [`evidence/eng-p0-p1/`](evidence/eng-p0-p1/README.md) and
> [`evidence/audit-followups-2026-12-24/`](evidence/audit-followups-2026-12-24/README.md).
> The stacked P10-P25 work merged through #12-#22, #19 and #20 on
> 2026-12-23, and #25 (`3cf71ba`) added Windows packaging, UTF-8 path fixes,
> `SyncTransforms`/asset-root correctness fixes and ENG-P2-003 scene v3
> identity. Hosted CI runs on Linux, Windows and Fedora. This document is kept
> as the P00-P25 history; its status lines predate those merges except where
> noted below.

| | |
| --- | --- |
| Original audit | 2026-11-15; `0b77169` plus the original 40 modified files (historical basis) |
| Latest implementation review | **2026-11-18**; source, tests, evidence and delivery audit |
| Audited working tree | `8155f1587f823b5e27264ec52e42781e11e3bb3c` on `feat/production-readiness-p23-p25-sandbox-gate-c`, plus existing uncommitted changes; source continued changing during review |
| Default branch verified remotely | `main` at `71e9c2fb58b12494740ee29b807bb6be4b7047fa`; P00–P09 merged; protection flag **false** |
| Completion rule | Separate implemented scope, snapshot-specific local acceptance, and full §14 delivery/release acceptance; neither code presence nor a merged PR proves every acceptance item |
| Latest audit evidence | [Findings, 26-phase ledger, commands, probes and source fingerprints](evidence/roadmap-audit-2026-11-18/README.md) |
| P23–P25 completion pass | **2026-11-18, after the audit.** AUD-01–03 fixed with regressions. Final-snapshot matrix (327/327), strict-budget real-GL runs, two-hour multi-lap soak, package and source checks. Branch published as [draft PR #17](https://github.com/NovrusShehaj/2D-3D-GameEngine/pull/17). [Evidence](evidence/p23-p25/README.md). Gate C **NOT PASSED** |
| Historical records | Original `.cursor/` documents and the dated phase records remain preserved; owner-approved phase-specific exceptions are not revoked or expanded |

Status vocabulary: **COMPLETE**, **PARTIALLY COMPLETE**, **INCOMPLETE**, **UNVERIFIED**, **OBSOLETE / SUPERSEDED**. "Complete locally" identifies a tested scope/snapshot, not automatic CI/OS/review/merge or release acceptance. Readiness scale: 0 (missing) to 5 (production-validated).

## Current implementation audit — 2026-11-18

**The plan is not 100% complete. Gates A, B and C are NOT PASSED.** Accepted historical scope completions are **P00, P02, P03 and P04**, including their documented pre-CI/local-evidence alternatives or owner waivers. This preserves their accepted records; it does not certify every unwaived §14 requirement on the current tree. P07–P09 have complete original local scopes and merged PRs, but hosted/platform acceptance remains open. P10–P22 have substantial historical local acceptance and open/unmerged PRs. P23–P25 now have real code/tests, but confirmed defects, incomplete acceptance and unpublished/unfinished delivery remain.

Fresh audit: Release build succeeds; **34/35** tests pass in the audit's isolated-software environment, with the 60-second Tutorial3D smoke timing out. It also times out in a same-environment retry under sanitizer load, then passes in **55.95 s** after that load finishes; the Intel-driver run passes in **1.35 s**. Software Mesa with its default workers passes in **16.97 s** (the slower comparison used `LP_NUM_THREADS=0`, which normal Release CI does not set). These comparisons use different driver/load conditions, not a proven logic regression or a single clean full-suite run. The eight advanced/streaming cases pass **8/8 ASan+UBSan** and **8/8 TSan** on the built snapshot; this is not a new full 38-test TSan pass. Existing source edits continued during review and are recorded separately. No implementation code was edited by this audit.

Confirmed open findings ([details/reproductions](evidence/roadmap-audit-2026-11-18/README.md)):

- **AUD-01 / P1 / P23–P25:** navigation cancellation removes admission accounting while work continues; a `maxPending=1` probe queues 32 jobs and retains 33 geometry owners while reporting pending=0. The sandbox also ignores rejected navigation submissions.
- **AUD-02 / P1 / P25:** the streaming budget timer/byte assertion omits navigation publication and payloads; deterministic settling reports its last sub-update rather than total work. A P22-only reference capture is not full sandbox budget acceptance.
- **AUD-03 / P2 / P24:** infinite camera FOV passes clustered-light validation and reaches NaN-to-int undefined behavior; the independent float-cast sanitizer probe fails as expected.
- **AUD-04 / P1 acceptance / P25:** the retained two-hour run exits cleanly but has only one lap and almost no further driving/loading; RSS evidence is header-only and its source fingerprint predates later fixes. It does not pass current multi-lap Gate C soak acceptance.
- **AUD-05–06 / acceptance/delivery:** no stable final-head full matrix/package/soak proof for P23–P25; retained failures and an external Clang warning remain visible. The combined branch is not remote and has no PR. P24 feature budgets and Gate C agent/frame targets are not approved.

### Post-audit P23–P25 completion pass — 2026-11-18

This pass ran after the audit, on `feat/production-readiness-p23-p25-sandbox-gate-c`, and responds to its findings. The audit text above is kept as reviewed. [Evidence](evidence/p23-p25/README.md). Snapshot for the matrix, soak and first strict lap: `50d29c9`. Final code head: `2214e05`. Its only change since `50d29c9` is the OpenWorld executable's CSV and memory-line writer, which no CTest executes. That target was rebuilt with zero warnings in all nine configurations, and the strict loop and packages were rerun on it.

| Finding | Status | Evidence |
| --- | --- | --- |
| AUD-01 | **Fixed** (`c9c4cf9`) | Replaced or removed navigation builds stay counted against `maxPending` until their job finishes. Queued builds are skipped and drop their geometry. `Request` reports capacity, and the sandbox retries rejected tiles. Regression: `CancellationChurn`. The audit probe, relinked against the fix, no longer reproduces (1 job, 1 geometry owner). |
| AUD-02 | **Fixed** (`c9c4cf9`; attribution and hitch fixes `603579e`–`50d29c9`) | Streaming time per rendered frame covers world updates, uploads, unloads, rebases and navigation publication and retries. Payloads include navigation tiles, retained inputs and in-flight reservations. Strict real-GL lap **PASS** at `50d29c9`: peak 1.32 ms wall / 0.98 ms CPU, 38.9 MB. Final-head strict loop: **PASS**, three laps in 62 min at `2214e05`: peak 1.70 ms CPU and 0 frames over 2 ms of CPU; 7 preempted-only overruns (≤3.90 ms wall, no voluntary blocking; a pure wall-clock reading would fail). |
| AUD-03 | **Fixed** (`c9c4cf9`) | `ValidateCamera` checks for finite and range-valid values and throws in clustered lighting and the renderer; values are clamped as floats before integer conversion. 13 negative tests; the audit's float-cast UBSan probe passes. |
| AUD-04 | **Addressed** | New two-hour real-time soak on `50d29c9`, fingerprinted and source-unchanged at both ends: **5 complete laps**, 21,218 loads, 0 recoveries, exit 0, clean shutdown. Per-lap resources and per-minute memory lines are populated, plus an external RSS sampler. Heap in-use bytes stay flat across laps, both in the headless probe and in the final-head real-GL loop. RSS grows about 1 MB per lap in the same steps as allocator-reserved bytes (retention, not live objects); it was flat for the soak's last 24 minutes. A plateau beyond two hours is not shown. |
| AUD-05 | **Addressed locally** | 327/327 CTest across nine GCC/Clang Debug/Release/ASan+UBSan/TSan/DevUI configurations at `50d29c9`, 0 warnings; the whole-suite TSan run passes 38/38. Install with 82 standalone public headers, a relocated consumer, the OpenWorld sample package and a source candidate (full suite) all pass at the final head. Published as [draft PR #17](https://github.com/NovrusShehaj/2D-3D-GameEngine/pull/17). The matrix overlapped the soak, which is disclosed in the evidence. |
| AUD-06 | **Partially addressed** | The Recast warning is suppressed only on the vendored target, behind a compiler check; 0 warnings everywhere. P24 budgets, Gate C agent and frame targets, hosted CI and other OSes remain open. |

### Current phase status ledger

| Phase | Implemented scope | Local proof / remaining acceptance | Delivery | Overall |
| --- | --- | --- | --- | --- |
| P00 | Committed baseline, deterministic harness, build/install/source evidence | Accepted historical scope complete | PR #1 merged; pre-CI local alternative | COMPLETE — accepted historical scope |
| P01 | GCC/Clang/OS workflows, format/graphics jobs and CI definitions | Definitions implemented; hosted acceptance deferred | PR #2 merged; main protection is false | PARTIALLY COMPLETE |
| P02 | MIT licence, dependency policy/notices, release hygiene and historical secret scan | Accepted historical scope complete | PR #3 merged; future scans/dependency changes remain per-change duties | COMPLETE — accepted historical scope |
| P03 | Logging/assertions, configurable memory/frame arena and private seams | Accepted historical scope complete under documented CI waiver | PR #4 merged | COMPLETE — accepted historical scope |
| P04 | Fixed steps/interpolation/catch-up cap, idle waits and frame limiting | Accepted historical scope complete under documented CI waiver | PR #5 merged | COMPLETE — accepted historical scope |
| P05 | Window/platform boundary, input enums, GL loader/events and OS job definitions | Implemented and Linux-verified; Windows/macOS/manual checks open | PR #6 merged | PARTIALLY COMPLETE |
| P06 | GL 3.3 resources/state/diagnostics, primitive rendering and image tests | Implemented/local image evidence; explicit CI image acceptance open | PR #7 merged | PARTIALLY COMPLETE |
| P07 | Asset roots, typed cache/lifetime, image/text/JSON loaders and placeholders | Original local scope complete; full unwaived delivery criteria not established | PR #8 merged; hosted/OS coverage open | PARTIALLY COMPLETE — local scope complete |
| P08 | Sprite batching, atlases, camera, tiles/text/debug and Tiled import | Original local scope complete; hosted/OS coverage open | PR #9 merged | PARTIALLY COMPLETE — local scope complete |
| P09 | Sparse-set scenes/entities/components/events/systems and JSON transitions | Original local scope complete; hosted/OS coverage open | PR #10 merged; main at 71e9c2f | PARTIALLY COMPLETE — local scope complete |
| P10 | Swept 2D collisions/queries/triggers and platformer controller | Historical local acceptance; CI-runner baseline and per-OS checks open | PR #11 open/unmerged | PARTIALLY COMPLETE |
| P11 | miniaudio WAV/OGG/MP3, voices/music/buses/focus policy and null device | Historical decode/mix/ASan/TSan evidence; physical audible/OS checks open | PR #11 open/unmerged | PARTIALLY COMPLETE |
| P12 | Actions/rebinding/replay, sprite animation, saves/checkpoints, UI/camera/particles | Implemented and used by the 2D slice; historical local acceptance | PR #14 open/unmerged | PARTIALLY COMPLETE |
| P13 | Lumen Leap 2D slice, playthrough/replay/soaks, Linux package and tutorial | Slice implemented; Gate A NOT PASSED | PR #14 open/unmerged | PARTIALLY COMPLETE |
| P14 | Meshes/materials/camera, bounded glTF hierarchy import, PBR/sRGB/HDR | Historical local import/image acceptance; prerequisite/OS/hosted gates open | PR #12 draft/unmerged | PARTIALLY COMPLETE |
| P15 | Cascaded/spot shadows, IBL/post effects, culling/instancing/GPU statistics | Historical local image/culling/resource acceptance | PR #12 draft/unmerged | PARTIALLY COMPLETE |
| P16 | Jolt bodies/constraints/CCD/queries/characters/interpolation/debug/spatial audio | Historical deterministic regressions; vehicle extensions now also present | PR #13 draft/unmerged | PARTIALLY COMPLETE |
| P17 | glTF skeletons/skins, GPU skinning, sampling/blends/state machine/root translation | Historical pose/image/100-character acceptance | PR #13 draft/unmerged | PARTIALLY COMPLETE |
| P18 | Lantern Yard 3D slice, traversal/replay/soaks, Linux package and tutorial | Slice implemented; Gate B NOT PASSED | PR #15 draft/unmerged | PARTIALLY COMPLETE |
| P19 | Optional DevUI inspector, profiler/GPU timing/log history and hot reload | Historical local acceptance and shipping isolation evidence | PR #15 draft/unmerged | PARTIALLY COMPLETE |
| P20 | Bounded jobs, async decode/owner GPU publication, thread-safety audit and TSan job | Historical local acceptance at P20–P22 snapshots; not blanket proof for later edits | PR #16 draft/unmerged; Gate B open | PARTIALLY COMPLETE |
| P21 | Owner-approved bounded Lua bindings, root reads, contained errors and staged reload | Historical local acceptance including cached-audio cap regression | PR #16 draft/unmerged | PARTIALLY COMPLETE |
| P22 | Cooking/archives, cell volumes, terrain LOD/HLOD/collision and origin rebasing | Historical strict-budget/reference and 2h + ASan-hour acceptance; later streaming edits need final revalidation | PR #16 draft/unmerged; Gate B open | PARTIALLY COMPLETE |
| P23 | Wheeled vehicles, Recast/Detour/crowd, behaviour trees/traffic LOD and foot IK | AUD-01 fixed with a churn regression. Vehicle, path, crowd, traffic and IK tests pass in the final 327/327 matrix, including whole-suite TSan. N-agent and N-car baselines recorded; no agreed agent or frame target | [draft PR #17](https://github.com/NovrusShehaj/2D-3D-GameEngine/pull/17) (stacked on #16); hosted CI refused by billing ([run 83](https://github.com/NovrusShehaj/2D-3D-GameEngine/actions/runs/44298920981)); unreviewed | PARTIALLY COMPLETE — local implementation/acceptance complete |
| P24 | CPU clustered GL 3.3, SSAO/SSR/probes/fog/weather/occlusion and environmental audio | AUD-03 fixed with negative tests. Image and unit tests pass in the final matrix; per-feature GPU/CPU costs measured. ADR 0011 budgets are proposals, not owner-agreed | [draft PR #17](https://github.com/NovrusShehaj/2D-3D-GameEngine/pull/17); hosted CI refused by billing ([run 83](https://github.com/NovrusShehaj/2D-3D-GameEngine/actions/runs/44298920981)); unreviewed | PARTIALLY COMPLETE — local implementation/acceptance complete |
| P25 | 4 km OpenWorld town, drivable vehicle/on-foot character, traffic/pedestrians/day-night | AUD-02 fixed; strict real-GL runs pass 128 MiB / 2 ms; 2h soak of 5 laps with flat resources; packages and source candidate verified. Gate C NOT PASSED (C1, C5, C7; C6 Met locally (RSS qualification)) | [draft PR #17](https://github.com/NovrusShehaj/2D-3D-GameEngine/pull/17); hosted CI refused by billing ([run 83](https://github.com/NovrusShehaj/2D-3D-GameEngine/actions/runs/44298920981)); unreviewed | PARTIALLY COMPLETE |

### Preserved phase execution history

The following dated records describe their original scopes and snapshots. Current code/delivery classification is the ledger above; subsequent changes do not inherit old acceptance automatically.

<details>
<summary>Historical phase records and tracking through P22 (2026-11-15–17)</summary>

> **Phase 00 execution status (2026-11-15):** local scope complete on
> `feat/production-readiness-p00-baseline`. All Phase 00 acceptance checks
> pass; raw logs are in [`.agents/evidence/p00/`](evidence/p00/README.md).
> The §3.1 **Re-run** column is now **Yes** for every requirement row. The
> branch is published and [PR #1](https://github.com/NovrusShehaj/2D-3D-GameEngine/pull/1)
> is merged into `main`. The PR's GitHub Actions jobs never started because of
> the pre-existing billing blocker (B2), so the local logs were the review
> evidence.
>
> **Phase 01 status (2026-11-15):** the Clang matrix, dedicated format job,
> `unit`/`graphics` labels and CI presets, real-GLFW lifecycle test, and
> benchmark artifact upload are merged through
> [PR #2](https://github.com/NovrusShehaj/2D-3D-GameEngine/pull/2). **Hosted CI
> and branch protection were deferred by explicit owner instruction**; every
> GitHub Actions job still fails to start for the billing reason (B2). The
> local GCC/Clang matrices pass and are the accepted phase evidence. Hosted CI
> remains a release blocker. Local evidence:
> [`.agents/evidence/p01/`](evidence/p01/README.md).
>
> **Phase 02 status (2026-11-15):** licensing and release hygiene are complete
> on `feat/production-readiness-p02-licensing` and merged through
> [PR #3](https://github.com/NovrusShehaj/2D-3D-GameEngine/pull/3): MIT licence,
> copyright attribution, `THIRD_PARTY.md` policy/inventory, `CHANGELOG.md`,
> `CONTRIBUTING.md`, PR template, install/source-archive inclusion, tagging
> scheme, and a redacted full-history gitleaks scan with **0 findings**. The PR
> checks never started because of the external billing blocker (B2); P02 does
> not depend on CI. Local evidence:
> [`.agents/evidence/p02/`](evidence/p02/README.md).
>
> **Phase 03 status (2026-11-15):** core diagnostics, configurable memory, the
> per-frame scratch arena, and private test seams are implemented and verified
> on `feat/production-readiness-p03-core-diagnostics`.
> [PR #4](https://github.com/NovrusShehaj/2D-3D-GameEngine/pull/4) is merged.
> **GitHub Actions were deferred for this phase by explicit owner instruction**;
> the local ASan+UBSan matrix is the accepted evidence under the documented-
> alternative clause. Hosted CI remains P01 work. Local evidence:
> [`.agents/evidence/p03/`](evidence/p03/README.md).
>
> **Phase 04 status (2026-11-15):** the fixed-step accumulator,
> `FixedUpdate`, interpolation alpha, configurable catch-up cap, idle event
> waits, and optional vsync-off frame limiter are merged through
> [PR #5](https://github.com/NovrusShehaj/2D-3D-GameEngine/pull/5).
> D3, D11, and TIME-001 are closed. GitHub Actions remain deferred by the same
> owner instruction; local evidence:
> [`.agents/evidence/p04/`](evidence/p04/README.md).
>
> **Phase 05 status (2026-11-15):** the platform `Window` abstraction, engine
> input enums/Vec2, event queue, vendored glad loader, forward-compatible/debug
> context hints, `GL_KHR_debug` logging, generator-neutral presets, and
> Windows/macOS CI job definitions are merged through
> [PR #6](https://github.com/NovrusShehaj/2D-3D-GameEngine/pull/6) (merge
> commit `234fcb3`) and Linux-verified. Three-OS CI and the per-OS manual
> checklist have not executed, so
> Phase 05 is **PARTIALLY COMPLETE**. PLAT-001, API-001, and BUILD-001 remain
> partial; D8/D9 code fixes are in place but their cross-platform verification
> is deferred. C1 remains unresolved. Local evidence:
> [`.agents/evidence/p05/`](evidence/p05/README.md).
>
> **Phase 06 status (2026-11-16):** the OpenGL 3.3 `RenderDevice`, RAII shader/
> buffer/texture/framebuffer objects, blend/depth/scissor state, draw/state/
> resource counters, shader source-line diagnostics, offscreen image tests, and
> the textured-quad Sandbox are implemented and Linux-verified on Mesa
> llvmpipe and merged through [PR #7](https://github.com/NovrusShehaj/2D-3D-GameEngine/pull/7)
> (merge commit `9b5715d`); hosted CI remains blocked by billing (B2), so the
> image-test CI path and Windows/macOS execution are not claimed. P06 is
> therefore **PARTIALLY COMPLETE**, because its acceptance explicitly requires
> the CI software renderer.
>
> **Phase 07 status (2026-11-16):** asset-root resolution, typed generational
> handles, reference-counted cache/unload, PNG/JPEG (stb_image), text/shader
> source, and JSON (picojson) loaders, placeholders, and path sanitisation are
> implemented and Linux/llvmpipe-verified and merged through
> [PR #8](https://github.com/NovrusShehaj/2D-3D-GameEngine/pull/8) (merge
> commit `a96c1f6`). P07 is **COMPLETE (local implementation)**; hosted CI and
> Windows/macOS execution remain blocked by billing (B2).
>
> **Phase 08 status (2026-11-16):** sprite batching/atlases, Camera2D virtual
> resolution/integer scaling, chunked tilemaps, bitmap text, debug draw, and
> Tiled JSON import are implemented and Linux/llvmpipe-verified, and merged
> through [PR #9](https://github.com/NovrusShehaj/2D-3D-GameEngine/pull/9)
> (merge commit `70ab912`); hosted CI and Windows/macOS execution remain
> blocked by billing (B2).
>
> **Phase 09 status (2026-11-16):** the in-house sparse-set scene, generational
> entities, core components, ordered systems, event bus, scene manager, and
> versioned JSON serialization are implemented and Linux-verified, and merged
> through [PR #10](https://github.com/NovrusShehaj/2D-3D-GameEngine/pull/10)
> (merge commit `451aa73`); hosted CI and Windows/macOS execution remain
> blocked by billing (B2).

> **Phase 10–11 status (2026-11-16):** implementation and local automated
> verification are complete on the owner-requested combined branch
> `feat/production-readiness-p10-p11-physics-audio`, published with
> [PR #11](https://github.com/NovrusShehaj/2D-3D-GameEngine/pull/11).
> Swept 2D collision/controller and miniaudio playback are implemented; five
> GCC/Clang configurations pass all 7 CTest registrations, and the instrumented
> audio TSan suite passes. Evidence, five local box benchmarks and a short
> sample recording: [P10–P11 evidence](evidence/p10-p11/README.md).
> Overall status remains **PARTIALLY COMPLETE**: hosted CI/CI-runner benchmark,
> Windows/macOS execution, per-OS audible checks, and review/merge remain open.
> Native Wayland libdecor/GTK leaks were observed; full X11 sanitizer runs pass
> with leak detection enabled. No suppression or physical audio check is claimed.

> **Phase 12–13 status (2026-11-16):** implementation and local automated
> verification are complete on the owner-requested combined branch
> `feat/production-readiness-p12-p13-gameplay-slice`, stacked on the unmerged
> P10–P11 branch (published; [#14](https://github.com/NovrusShehaj/2D-3D-GameEngine/pull/14) targets the P10–P11 branch; hosted run 43983804476: every job refused by Actions billing, B2). P12 delivers the gameplay framework (input
> actions with rebinding and binding files, action latch/recordings, sprite
> animation state machine, game-state stack, versioned checksummed saves with
> atomic writes, checkpoints, camera follow, retained UI with gamepad navigation,
> particles, `Application::ProcessInput`). P13 delivers `samples/Platformer2D`
> ("Lumen Leap"), the recorded-input fake-platform playthrough, packaging with a
> fresh-directory verification, the tutorial/getting-started/API docs, release
> notes, and CI job definitions. Five GCC/Clang configurations plus audio TSan
> pass locally; evidence: [P12–P13](evidence/p12-p13/README.md).
> **P12 and P13 remain PARTIALLY COMPLETE** (hosted CI, Windows/macOS, review and
> merge), and **Release Gate A is NOT PASSED**: see the §12.1 record. No tag was
> created. Note: the P14–P17 branches were later built on this branch's
> work-in-progress commit `c85deba` (plus formatting commit `7e82506`, cherry-
> picked here as `cd7fd9e`); merge P10–P11 and P12–P13 before them.

> **Phase 14–15 status (2026-11-16): implementation/local verification complete;
> overall PARTIALLY COMPLETE.** Owner-requested combined branch
> `feat/production-readiness-p14-p15-render3d-lighting` is published with
> [draft PR #12](https://github.com/NovrusShehaj/2D-3D-GameEngine/pull/12).
> It starts from the existing P12–P13 WIP snapshot `c85deba`; **Gate A remains
> not passed**. Main-based PR ancestry includes earlier unmerged work; the
> [scoped 3D comparison](https://github.com/NovrusShehaj/2D-3D-GameEngine/compare/c85deba...feat/production-readiness-p14-p15-render3d-lighting)
> isolates the new work. The separate P12–P13 branch remains local.
> Static glTF PBR, HDR, 3D scene hierarchy, cascaded/spot shadows, sky/IBL,
> post effects, visibility/instancing and GPU statistics are implemented.
> Five GCC/Clang configurations pass the full 11/11 tests and final 3/3
> core/import/image rechecks; malformed imports are ASan/UBSan clean, GPU
> counts return to zero. [Evidence/recording](evidence/p14-p15/README.md).
> Gate A, hosted supported-OS/driver checks, review/cooling period and merge
> remain open. Hosted [run 72](https://github.com/NovrusShehaj/2D-3D-GameEngine/actions/runs/43956483716)
> reports all eleven jobs failed without returned steps/logs; see the evidence
> audit. No release/production-ready claim or merge is made.

> **Phase 16–17 status (2026-11-16): implementation/local acceptance complete;
> overall PARTIALLY COMPLETE.** Owner-requested combined branch
> `feat/production-readiness-p16-p17-physics-animation` starts from P14–P15
> `fa2fb03`; [draft PR #13](https://github.com/NovrusShehaj/2D-3D-GameEngine/pull/13)
> is published and stacked on that existing branch so the
> diff contains only P16–P17. Jolt rigid bodies/characters/queries/constraints/CCD,
> fixed-step interpolation/sync/debug lines and miniaudio spatial voices are
> implemented. glTF skins/TRS clips, GPU skinning, blends, state machine/events
> and optional translation root motion are implemented. The 100-character
> reference asserts 100 visible/skinned instances, one main draw and 7,200
> triangles. All five GCC/Clang configurations pass 14/14 CTest registrations;
> final affected rechecks pass 7/7 each, audio TSan 1/1, and source-archive
> checks 6/6. Local same-build physics replay is bit-identical at
> 30/60/144/irregular uncapped render schedules. Full and focused compiler,
> sanitizer, packaging and performance evidence is recorded in
> [P16–P17](evidence/p16-p17/README.md).
> Gate A, the P14 dependency's acceptance/merge, hosted supported-OS/driver
> checks, per-OS physical audio checks and review/cooling/merge remain open.
> Hosted [run 75](https://github.com/NovrusShehaj/2D-3D-GameEngine/actions/runs/43967707877)
> reports eleven failed jobs without returned steps/logs; no hosted pass is claimed.
> No production-ready claim or release tag is made.

> **Phase 18–19 status (2026-11-17): implementation/local verification complete;
> overall PARTIALLY COMPLETE; Release Gate B NOT PASSED.** Owner-requested
> combined branch `feat/production-readiness-p18-p19-slice3d-devtools` starts
> from P16–P17 and merges the final P12–P13 branch, so it contains P10–P17;
> [draft PR #15](https://github.com/NovrusShehaj/2D-3D-GameEngine/pull/15) is stacked on #13. P19 adds the profiler, GPU timer, log history,
> in-place asset reload and hot reloader to the engine, and the optional Dear
> ImGui `DevUI` target (off by default, never installed, absent from shipping
> builds and packages). P18 adds `samples/Scene3D` "Lantern Yard", its
> playthrough/replay/soak tests, Linux package, 3D tutorial and docs. Eight
> local configurations pass (20 CTest registrations; 23 with DevUI), with zero
> sanitizer findings and audio/log TSan clean. Gate B: B2–B6 and B8 met
> locally; B1, B7 and B9 not met (§12.2 record). Hosted CI, Windows/macOS,
> a reference machine, independent tutorial execution and review/merge remain
> open. [Evidence](evidence/p18-p19/README.md). Hosted
> [run 44024337691](https://github.com/NovrusShehaj/2D-3D-GameEngine/actions/runs/44024337691):
> all 14 jobs refused by Actions billing before any step ran; no hosted pass is
> claimed. No release tag is made.

> **Phase 20–22 status (2026-11-17): implementation/local acceptance COMPLETE; overall PARTIALLY COMPLETE.** Owner-approved combined branch `feat/production-readiness-p20-p22-jobs-scripting-streaming` is published in [#16 draft](https://github.com/NovrusShehaj/2D-3D-GameEngine/pull/16), stacked on P18–P19 (#15). P22 approval supplies P20's trigger; Q6 now approves Lua. The owner named this workstation and agreed **128 MiB nominal streamed CPU/GPU asset payloads** and **2 ms main-thread streaming work/frame**. Jobs, async decode/publication, Lua bindings/reload, cooking/archives, streaming volumes, terrain LOD/HLOD/collision and rebasing are implemented. All nine local configurations pass (27 tests, 30 with DevUI/TSan; 255 executions, no skips). Strict hardware-driver captures pass: async peak 1.05574 ms; streaming peak 0.928506 ms and 10,363,896 bytes over 1,201 frames. Installed/source packages pass. The corrected real two-hour soak passes (7,200.02 s / 54,142 loads), as does an additional ASan/UBSan hour (3,600.02 s / 27,072 loads), with zero final cells/reservations/bodies and no native leak findings. A final cached-audio cap fix passes eight focused configurations plus the repeated whole-suite TSan run. [Evidence](evidence/p20-p22/README.md). Gate B is **NOT PASSED**; this request authorizes implementation ahead of that prerequisite, not release or merge. Hosted CI, supported-OS acceptance and review/cooling remain open. See the P20–P22 execution records and ADRs 0008/0009.

### Phase tracking

| Phase | Branch | PR | State | Merge commit | Date |
| --- | --- | --- | --- | --- | --- |
| P00 | `feat/production-readiness-p00-baseline` | [#1](https://github.com/NovrusShehaj/2D-3D-GameEngine/pull/1) | Merged — local verification complete; CI jobs never started externally (B2) | `06d110e` | 2026-11-15 |
| P01 | `feat/production-readiness-p01-ci` | [#2](https://github.com/NovrusShehaj/2D-3D-GameEngine/pull/2) | Merged — workflow/toolchain integrated; hosted CI and branch protection deferred by owner (Q2) | `99483ed` | 2026-11-15 |
| P02 | `feat/production-readiness-p02-licensing` | [#3](https://github.com/NovrusShehaj/2D-3D-GameEngine/pull/3) | Merged — licensing/release hygiene complete; CI never started externally (B2) | `8524825` | 2026-11-15 |
| P03 | `feat/production-readiness-p03-core-diagnostics` | [#4](https://github.com/NovrusShehaj/2D-3D-GameEngine/pull/4) | Merged — local verification complete; GitHub Actions deferred by owner for this phase (P01) | `200ba0f` | 2026-11-15 |
| P04 | `feat/production-readiness-p04-frame-loop` | [#5](https://github.com/NovrusShehaj/2D-3D-GameEngine/pull/5) | Merged — local verification complete; GitHub Actions deferred by owner (P01/Q2) | `cdac984` | 2026-11-15 |
| P05 | `feat/production-readiness-p05-platform` | [#6](https://github.com/NovrusShehaj/2D-3D-GameEngine/pull/6) | Merged — implementation/Linux verification complete; three-OS CI and manual checklist pending; **PARTIALLY COMPLETE** | `234fcb3` | 2026-11-15 |
| P06 | `feat/production-readiness-p06-render-core` | [#7](https://github.com/NovrusShehaj/2D-3D-GameEngine/pull/7) | Merged — local verification complete; CI image acceptance open; **PARTIALLY COMPLETE** | `9b5715d` | 2026-11-16 |
| P07 | `feat/production-readiness-p07-assets` | [#8](https://github.com/NovrusShehaj/2D-3D-GameEngine/pull/8) | Merged — local verification complete; **COMPLETE (local)**; hosted CI/Windows/macOS unexecuted | `a96c1f6` | 2026-11-16 |
| P08 | `feat/production-readiness-p08-render2d` | [#9](https://github.com/NovrusShehaj/2D-3D-GameEngine/pull/9) | Merged — local 2D verification complete; **COMPLETE (local)**; hosted CI/Windows/macOS unexecuted | `70ab912` | 2026-11-16 |
| P09 | `feat/production-readiness-p09-scene` | [#10](https://github.com/NovrusShehaj/2D-3D-GameEngine/pull/10) | Merged — local scene verification complete; **COMPLETE (local)**; hosted CI/Windows/macOS unexecuted | `451aa73` | 2026-11-16 |

| P10 | `feat/production-readiness-p10-p11-physics-audio` | [#11](https://github.com/NovrusShehaj/2D-3D-GameEngine/pull/11) | Published — implementation/local automated checks complete; **PARTIALLY COMPLETE** pending hosted baseline/OS checks/review/merge | — | 2026-11-16 |
| P11 | `feat/production-readiness-p10-p11-physics-audio` | [#11](https://github.com/NovrusShehaj/2D-3D-GameEngine/pull/11) | Published — local decode/mixing/ASan/TSan complete; **PARTIALLY COMPLETE** pending per-OS audible/hosted checks/review/merge | — | 2026-11-16 |
| P12 | `feat/production-readiness-p12-p13-gameplay-slice` | [#14](https://github.com/NovrusShehaj/2D-3D-GameEngine/pull/14) | Published — implementation/local matrix complete; **PARTIALLY COMPLETE** pending hosted CI/review/merge | — | 2026-11-16 |
| P13 | `feat/production-readiness-p12-p13-gameplay-slice` | [#14](https://github.com/NovrusShehaj/2D-3D-GameEngine/pull/14) | Published — slice, playthrough, Linux package and docs complete locally; **PARTIALLY COMPLETE**; Gate A **NOT PASSED** (§12.1) | — | 2026-11-16 |

| P14 | `feat/production-readiness-p14-p15-render3d-lighting` | [#12 draft](https://github.com/NovrusShehaj/2D-3D-GameEngine/pull/12) | Published — implementation/local verification complete; **PARTIALLY COMPLETE** pending Gate A, hosted OS/driver checks, review/merge | — | 2026-11-16 |
| P15 | `feat/production-readiness-p14-p15-render3d-lighting` | [#12 draft](https://github.com/NovrusShehaj/2D-3D-GameEngine/pull/12) | Published — local images/culling/instancing/shadow bias/resource/timing checks pass; **PARTIALLY COMPLETE** pending prerequisites, hosted checks and review/merge | — | 2026-11-16 |

| P16 | `feat/production-readiness-p16-p17-physics-animation` | [#13 draft](https://github.com/NovrusShehaj/2D-3D-GameEngine/pull/13) | Published — implementation/local acceptance complete; **PARTIALLY COMPLETE** pending prerequisites, hosted checks and review/merge | — | 2026-11-16 |
| P17 | `feat/production-readiness-p16-p17-physics-animation` | [#13 draft](https://github.com/NovrusShehaj/2D-3D-GameEngine/pull/13) | Published — local pose/image/100-character acceptance complete; **PARTIALLY COMPLETE** pending prerequisites, hosted checks and review/merge | — | 2026-11-16 |
| P18 | `feat/production-readiness-p18-p19-slice3d-devtools` | [#15 draft](https://github.com/NovrusShehaj/2D-3D-GameEngine/pull/15) | Published — Lantern Yard slice, playthrough/soak, Linux package, tutorial/docs complete locally; **PARTIALLY COMPLETE**; Gate B **NOT PASSED** (§12.2) | — | 2026-11-17 |
| P19 | `feat/production-readiness-p18-p19-slice3d-devtools` | [#15 draft](https://github.com/NovrusShehaj/2D-3D-GameEngine/pull/15) | Published — DevUI, profiler, GPU timer, hot reload complete; both variants green locally; **PARTIALLY COMPLETE** pending hosted CI/review/merge | — | 2026-11-17 |
| P20 | `feat/production-readiness-p20-p22-jobs-scripting-streaming` | [#16 draft](https://github.com/NovrusShehaj/2D-3D-GameEngine/pull/16) | Published — implementation/local acceptance **COMPLETE**; overall **PARTIALLY COMPLETE** pending prerequisite/hosted/review gates | — | 2026-11-17 |
| P21 | `feat/production-readiness-p20-p22-jobs-scripting-streaming` | [#16 draft](https://github.com/NovrusShehaj/2D-3D-GameEngine/pull/16) | Published — implementation/local acceptance **COMPLETE**; overall **PARTIALLY COMPLETE** pending prerequisite/hosted/review gates | — | 2026-11-17 |
| P22 | `feat/production-readiness-p20-p22-jobs-scripting-streaming` | [#16 draft](https://github.com/NovrusShehaj/2D-3D-GameEngine/pull/16) | Published — implementation/local acceptance **COMPLETE**; overall **PARTIALLY COMPLETE** pending prerequisite/hosted/review gates | — | 2026-11-17 |
| P23 | `feat/production-readiness-p23-p25-sandbox-gate-c` | [#17 draft](https://github.com/NovrusShehaj/2D-3D-GameEngine/pull/17) | Published — AUD-01 fixed; local acceptance **COMPLETE**; overall **PARTIALLY COMPLETE** pending prerequisite/hosted/review gates and C5 targets | — | 2026-11-18 |
| P24 | `feat/production-readiness-p23-p25-sandbox-gate-c` | [#17 draft](https://github.com/NovrusShehaj/2D-3D-GameEngine/pull/17) | Published — AUD-03 fixed; local acceptance **COMPLETE**; overall **PARTIALLY COMPLETE**; per-feature budgets unapproved | — | 2026-11-18 |
| P25 | `feat/production-readiness-p23-p25-sandbox-gate-c` | [#17 draft](https://github.com/NovrusShehaj/2D-3D-GameEngine/pull/17) | Published — AUD-02/04/05 addressed; strict runs, soak, packages pass locally; **PARTIALLY COMPLETE**; Gate C **NOT PASSED** (§12.3) | — | 2026-11-18 |

**Completion audit (2026-11-16):** P00–P09 are merged into `main`; P09 is
merged through PR #10 as `451aa73` and is complete for its local acceptance
criteria. P08 is
merged through PR #9 as `70ab912` and is complete for its local acceptance
criteria. P07 is
merged through PR #8 as `a96c1f6` and is complete for its local acceptance
criteria. P06 is merged through PR #7 as `9b5715d` but remains **PARTIALLY
COMPLETE** until its explicit CI software-renderer criterion runs. P05 is
merged through PR #6 as `234fcb3` and is Linux-verified. The integrated tree
passes the local GCC/Clang, ASan+UBSan, lifecycle, packaging, and
installed-header checks. Phase 00, Phase 02, and Phase 03 are complete. P05
remains partially complete until Windows/macOS CI and the per-OS manual
checklist run. Phase 01's workflow/toolchain is complete, but its hosted CI and branch-protection
acceptance criteria are deferred by explicit owner instruction and remain
release blockers. P01 was merged after P02/P03 because of that deferral; the
dependency order was overridden knowingly, not by a failed check being treated
as a pass.

---

</details>

## 1. Executive Summary

### Scope

Audit implemented code, tests, retained evidence and actual Git delivery across P00–P25; update the roadmap without implementing fixes or overwriting ongoing work. The original `.cursor/` audit remains historical. The [2026-11-18 audit](evidence/roadmap-audit-2026-11-18/README.md) and current ledger above are authoritative for this review.

### Current verified state

The current feature tree is a C++17 **experimental 2D/3D engine with an advanced sandbox prototype**. It contains:

- Engine-owned platform/input, fixed-step lifecycle/interpolation, diagnostics, configurable memory and typed assets/scenes/events.
- 2D sprites/tiles/text/particles, swept collision and character control; miniaudio effects/music/buses; actions/rebinding/replay, saves/checkpoints, camera/UI and the Lumen Leap slice.
- glTF mesh/material/hierarchy/skin import, HDR/PBR/shadows/IBL/post effects, visibility/instancing/timers, Jolt bodies/characters/queries/constraints/CCD, skeletal animation and the Lantern Yard slice.
- Optional DevUI/profiler/hot reload, pooled CPU jobs, async owner-thread publication, bounded Lua gameplay, packed cooking, streamed terrain/LOD/HLOD/collision and rebasing.
- P23 vehicles, Recast/Detour navigation/crowds, behaviour trees/traffic LOD and foot IK; P24 clustered forward rendering, SSAO/SSR/probes/fog/weather/occlusion and environmental audio; P25's town/driving/on-foot OpenWorld prototype.
- 35 default CTest registrations / 38 with DevUI and 82 installable-header candidates. Tools and tests exist; the current review does not imply all final-head, OS, package or release criteria have passed. *Completion pass:* all 82 installed headers compile standalone, and the full suites pass at the P23–P25 snapshot on Linux.

**Default `main` is different:** remote main is still `71e9c2f`, through P09. Later features are in open PRs or the local P23–P25 branch. Existing uncommitted implementation/docs continued changing during this audit; snapshot receipts distinguish tested and later content. *Completion pass:* the P23–P25 work is committed and published as [draft PR #17](https://github.com/NovrusShehaj/2D-3D-GameEngine/pull/17), stacked on #16.

### Key findings

1. The old claims that gameplay/3D/audio/UI/scripting are absent are superseded by actual implementations. Presence, local acceptance and full delivery are now classified separately.
2. P00/P02/P03/P04 retain their accepted historical completion records and specific waivers. P01 activation/protection and P05/06 acceptance remain partial; P07–P09 are locally complete, not unqualified all-platform/CI completion.
3. P10–P22 have broad retained local evidence, including earlier strict streaming capture/soaks, but PRs #11–#16 remain open and release prerequisites remain unmet.
4. P23–P25 are implemented substantially, with fresh valid-input ASan/Tsan subset passes; navigation bounds, sandbox budget coverage and invalid camera input have confirmed gaps (AUD-01–03). The older two-hour log does not prove current multi-lap leak-free traversal (AUD-04). *Completion pass:* AUD-01–03 are fixed with regressions. A final-snapshot matrix, strict-budget runs and a five-lap two-hour soak exist ([record](#post-audit-p23p25-completion-pass--2026-11-18)).
5. Hosted CI still has no passing acceptance evidence; main is unprotected. P24 feature budgets and the full Gate C workload/agent target have not been agreed. Linux proof does not substitute for supported-OS/manual checks or independent tutorial acceptance.

### Overall production-readiness verdict

| Question | Verdict | Confidence |
| --- | --- | --- |
| 2D capabilities | Implemented and historically locally tested; **Gate A NOT PASSED** | High for code/evidence; supported OS unverified |
| 3D capabilities | Implemented and historically locally tested; **Gate B NOT PASSED** | High for code/evidence; production validation open |
| Advanced sandbox | Working prototype and tests exist; defects/acceptance/delivery incomplete; **Gate C NOT PASSED** | High for partial status |
| Small games / outside developers | Experimental use is possible; production support and release acceptance are unproven | High |
| Full roadmap / unqualified §14 completion | **Not established**; accepted historical exceptions remain explicitly qualified | High |

### Current blockers

| Item | Current disposition |
| --- | --- |
| Original uncommitted baseline / licence gaps | Closed by P00/P02; do not confuse them with new unfinished P23–P25 work |
| Hosted CI / main protection | P01 partial: latest published run 82 failed before steps; main protection=false; owner deferral remains a release blocker |
| Missing renderer/gameplay/3D capability | Superseded: code exists through P25; quality/acceptance gaps remain |
| Platform / manual acceptance | Windows/macOS execution, package/audio/controller checks and independent tutorial acceptance remain open |
| Code and budget findings | AUD-01–03 fixed with regressions (`c9c4cf9`); whole-sandbox strict budget runs pass on Linux. Agent and frame targets and P24 budgets are still unagreed |
| Final snapshot / soak / delivery | Final-snapshot matrix, packages and five-lap soak complete locally (RSS growth attributed to allocator retention). Published as [draft PR #17](https://github.com/NovrusShehaj/2D-3D-GameEngine/pull/17); hosted CI, review and merge open |

---

## 2. Historical Audit Methodology and Evidence (2026-11-15)

This section preserves the original audit method/counts, not current coverage. For the current source/evidence review, refreshed commands, snapshot hashes and probes, see the [2026-11-18 audit](evidence/roadmap-audit-2026-11-18/README.md).

### Documents reviewed

| Document | Requested path | Actual path | Read |
| --- | --- | --- | --- |
| Original plan | `.agents/production-readiness-plan.md` | `.cursor/production-readiness-plan.md` (455 lines) | Complete |
| Completion report | `.agents/production-readiness-completion-report.md` | `.cursor/production-readiness-completion-report.md` (169 lines, includes uncommitted 2026-11-02 addendum) | Complete |

**Path discrepancy:** `.agents/` did not exist before this audit. Both source documents live in `.cursor/`. This roadmap was written to `.agents/` as instructed; the originals were not moved or edited. See open question Q1.

Also read in full: `README.md`, `docs/development.md`, `docs/release.md`, `docs/performance.md`, `CMakeLists.txt`, `CMakePresets.json`, `.github/workflows/ci.yml`, `.gitignore`, `.clang-format`, `cmake/*`, `scripts/*`, `tests/consumer/*`.

### Repository areas inspected

All nine public engine headers, all eight engine translation units, `src/Engine/Memory/Backing.hpp`, the sample, the benchmark, and the test harness (`TestMain.cpp`, `TestFramework.hpp`, `FakePlatform.cpp`, `AllocationProbe.cpp`) were read line by line. Test case bodies were counted and scanned, not read in full. `.cursor/evidence/` (110 files) was inventoried; `environment.json` was sampled.

Technology actually in use at audit time: C++17, CMake ≥ 3.21, GLFW ≥ 3.3, GLM, OpenGL 3.3 core (context creation and `glViewport`/`glClear` only), static library only, Python 3 helper scripts, GitHub Actions. **P05 removed GLM from the build and added the vendored glad loader.**

### Tests and commands executed

All run from the repository root on 2026-11-15. Build outputs went to a scratch directory outside the repository.

| # | Command (abbreviated) | Result | Readiness evidence? |
| --- | --- | --- | --- |
| 1 | `which cmake ninja`; `pkg-config --modversion glfw3 glm`; `ls /usr/include/GLFW /usr/include/glm` | All absent | Explains limitation L1 |
| 2 | `g++ -std=c++17 -Wall -Wextra -Wpedantic -Wconversion -Wsign-conversion -Wshadow -Werror -Iinclude -O0 -g <3 memory .cpp> <TestMain + 5 memory tests + AllocationProbe>` then run | Build 0, run 0: **34 passed, 0 failed** | Yes — memory, debug |
| 3 | Same with `-O3 -DNDEBUG` | Run 0: 34 passed | Yes — memory, release |
| 4 | Same with `-O1 -g -fsanitize=address,undefined -fno-omit-frame-pointer` | Run 0: 34 passed, no sanitizer output | Yes — memory, ASan+UBSan |
| 5 | `clang++ … -Werror -fsanitize=address,undefined` | **Build failed:** `LinearAllocatorTest.cpp:19: unused variable 'kTiny' [-Wunused-const-variable]` | Yes — defect D2 |
| 6 | Same as 5 without `-Werror` | 1 warning; run 0: 34 passed | Yes — memory, second compiler |
| 7 | `<memory test binary> --intentional-failure` / `--filter=nonexistent` | Exit 1 / exit 3 | Yes — failures propagate |
| 8 | `g++ -fsyntax-only` on each `include/Engine/Memory/*.hpp` | No errors | Partial — 4 of 9 engine headers |
| 9 | `python3 scripts/format.py --check` | Exit 2: `BLOCKED: … 'clang-format-18'` (host has clang-format 23.1.3) | Yes — gate fails closed; not reproducible here |
| 10 | `python3 -c "yaml.safe_load(open('.github/workflows/ci.yml'))"` | Parses | Weak — syntax only |
| 11 | `gh run list`, `gh run view 35354202656` | 2 runs, both `failure` in 3–5 s; annotation: "job was not started because recent account payments have failed or your spending limit needs to be increased" | Yes — CI never executed |
| 12 | `git status`, `git diff --stat`, `git diff -w --stat`, `git branch -a -vv`, `git diff --check` | 40 modified tracked files; only `main` and `origin/main` exist; whitespace check clean | Yes — blocker B1 |
| 13 | `grep -rn "Memory::\|GetLinearAllocator\|GetPoolAllocator"` over engine, sample, benchmark | Only `Application.cpp:78,201` (Init/Shutdown) and the benchmark | Yes — finding D7 |
| 14 | `grep -rn "HeaderSelfContain\|validate.py"` | Referenced nowhere except old evidence inventories | Yes — finding D5 |
| 15 | `grep -rnE "TODO\|FIXME\|HACK\|XXX"` over authored code | No matches | Weak |

### Evidence limitations

| # | Limitation | Consequence |
| --- | --- | --- |
| L1 | CMake, GLFW headers, and GLM headers are not installed on the audit host. Nothing was installed. | The CMake build, the 27 `input`/`application` test cases, the Sandbox smoke, the install/consumer check, the source-archive check, and the benchmark were **not re-run**. |
| L2 | The 2026-11-02 addendum in the completion report records passing gates but retains no logs. `.cursor/evidence/` holds only the original host's logs, several of which show failures (sanitizer link, format, physical smoke). | Addendum claims are treated as *reported*, not *verified*. |
| L3 | No GPU, display, controller, or non-Linux machine was exercised. | All physical-device and cross-platform behaviour is UNVERIFIED. |
| L4 | No secret-content scan was performed. | **Resolved in Phase 02:** gitleaks 8.30.1 scanned all 19 commits reachable from all refs with redaction; 0 findings. See `docs/security-scan.md`. |
| L5 | Benchmark numbers in `docs/performance.md` come from a different machine (`.cursor/evidence/environment.json`: Fedora 43, i5-14500T). | Not reproduced; treat as indicative only. |

**Resolved in Phase 00:** L1 (CMake, GLFW, GLM, and clang-format 18 were installed user-level and every previously blocked gate was re-run) and L2 (the new logs are retained under `.agents/evidence/p00/`). L3–L5 remain; the fresh benchmark runs are host-specific and do not replace the historical table.

### Confidence assessment

- **High:** what exists and what is absent; memory subsystem correctness; Git and CI state; licensing state.
- **Medium:** packaging behaviour and teardown on real drivers beyond the P00 smoke; the deterministic input, application, timing, and memory tests were re-run in P00.
- **Low / Unverified:** anything involving a real GPU, display server, controller, Windows, or macOS.

---

## 3. Original Plan vs. Verified Implementation

**Historical baseline:** the original requirement/defect audit and its dated execution amendments below retain their snapshot meaning. Use the current ledger and AUD-01–06 for current-tree status; old line numbers/test counts are not present coverage claims.

### 3.1 Requirements traceability

"Reported" is the latest status in the completion report including its addendum. "Re-run" says whether this audit executed evidence for the item. Phase 00 refreshed every **Re-run** cell against `.agents/evidence/p00/`; the **Evidence** column keeps the audit reference and adds the P00 artefact only where the verdict changed.

| ID | Requirement | Plan ref | Reported | Verified status | Re-run | Evidence | Remaining gap / risk | Next action |
| --- | --- | --- | --- | --- | --- | --- | --- | --- |
| MEM-001 | Pool storage and free contracts | plan §4 | DONE | **COMPLETE** | Yes | `PoolAllocator.cpp:17-35,72-74,99-115`; 10 pool tests pass under ASan+UBSan on 2 compilers | None blocking | Keep; protect with CI (P01) |
| MEM-002 | Linear arithmetic and lifetime | plan §4 | DONE | **COMPLETE** | Yes | `LinearAllocator.cpp:28-36`; 9 linear tests pass | None blocking | Keep |
| MEM-003 | Unique ownership, service lifecycle | plan §4 | DONE | **COMPLETE** | Yes (P00/P03) | `Allocator.hpp:43-46`; `Memory.cpp`; P03 adds `MemoryConfig` sizes, the frame-arena reset, and private test seams; 68 tests pass | No persistent application-level consumer beyond the frame arena, by design; use the pool or heap for persistent state | Keep |
| LIFE-001 | Teardown and callback ownership | plan §4 | DONE (local) | **PARTIALLY COMPLETE** | Yes (P00/P01) | `Application.cpp:76-97,177-204,265-304`; `InputSystem.cpp:117-146`; P00 smoke; P01 100-cycle real Application lifecycle test | Hosted graphics job deferred by owner; local lifecycle test is repeatable | P01 |
| BUILD-001 | Reproducible target-based build | plan §4 | DONE (local) | **PARTIALLY COMPLETE** | Yes (P00/P01/P03/P05/P06/P07/P08/P09) | `CMakeLists.txt`; P05 removes the generator/compiler pin from base presets and adds Windows/macOS jobs; P06 adds the render target/image tests; P07 adds private vendored parser objects; P08 adds Render2D and font objects; P09 adds scene/serialization; 41 public headers | Windows/macOS jobs and manual verification have not executed; Linux is verified | P05, P06, P07, P08, P09 |
| TEST-001 | Runnable tests for the real API | plan §4 | DONE (local) | **PARTIALLY COMPLETE** | Yes (85 of 85 + render/render2d) | `TestMain.cpp`; 85 cases pass in Debug/Release/Sanitize with GCC and Clang; P01 labels/lifecycle; P03 assertion wrapper; P04 timing tests; P05 Windows/macOS jobs; P06 render-core image tests; P07 asset/fuzz; P08 2D image/reference/stress; P09 scene lifetime/serialization/transition | Hosted CI deferred; Windows/macOS jobs and hosted image/fuzz tests remain unexecuted | P01, P05, P06, P07, P08, P09 |
| INPUT-001 | Frame edges, deltas, focus | plan §4 | DONE | **VERIFIED (deterministic)** | Yes (P00) | `Keyboard.cpp:18-47`; `Mouse.cpp:25-36,60-73`; `Application.cpp:226-228`; P00 suite in three configurations + Clang | Physical devices never tested | Manual check in P05/P13 |
| INPUT-002 | Gamepad membership, stable handles | plan §4 | DONE | **VERIFIED (deterministic)** | Yes (P00) | `InputSystem.cpp:110-112,170-211`; `Gamepad.cpp:13-49`; P00 suite in three configurations + Clang | Physical hotplug never tested | Manual check in P05/P13 |
| INPUT-003 | Bounded Unicode text, callback containment | plan §4 | DONE | **VERIFIED (deterministic)** | Yes (P00) | `Keyboard.cpp:113-152`; `InputSystem.cpp:18-25`; P00 suite in three configurations + Clang | IME composition unsupported and untested | Manual/native check in P05 |
| PLAT-001 | Context and framebuffer contract | plan §4 | DONE (addendum) | **PARTIALLY COMPLETE** | Yes (smoke + lifecycle + P05) | P05 `Platform/Window`, event queue, forward-compatible/debug hints, glad loader, content scale; P01 lifecycle test | Windows/macOS CI and the per-OS resize/minimize/fullscreen/high-DPI/focus/controller checklist remain open | P05 |
| TIME-001 | Run-loop timing and exit | plan §4 | DONE | **COMPLETE** | Yes (P00/P04) | P00 timing/pause tests; P04 fixed-step accumulator, catch-up cap, interpolation alpha, event waits while idle, optional frame limiter, and injected-clock tests | None blocking; D3 and D11 are closed | Keep |
| PERF-001 | Measured baselines | plan §4 | DONE (addendum) | **PARTIALLY COMPLETE** | Yes (5 runs) | `benchmarks/FoundationBench.cpp`; `docs/performance.md`; P01 `foundation-benchmark-csv` artifact upload; local five-run evidence | Hosted artifact upload not executed; fresh numbers are host-specific; vsync pacing unmeasured | P13 |
| CI-001 | Continuous release evidence | plan §4 | BLOCKED | **INCOMPLETE** | Yes (local) | `.github/workflows/ci.yml`; Linux/Clang/Windows/macOS/format/graphics jobs; local matrix passes; `gh run view` still shows billing failures | Zero jobs have ever executed; hosted activation and branch protection deferred by owner (Q2) | P01 |
| REL-001 | Distribution, version, licensing | plan §4 | BLOCKED | **PARTIALLY COMPLETE** (licensing met) | Yes (P00/P02) | `CMakeLists.txt:178-206`; P00 relocated consumer + source archive; P02 MIT `LICENSE`, `THIRD_PARTY.md`, `CHANGELOG.md`, `CONTRIBUTING.md`, PR template, install/source-archive inclusion, tagging scheme, 0-finding scan | No release tag (excluded by P02); CI and hardware gates remain | Tag at a release gate |
| DOC-001 | Honest README and dev docs | plan §4 | BLOCKED | **PARTIALLY COMPLETE** | Yes (P00/P02/P03/P05) | `README.md` accurate; P02 licensing/dependency rules; P03 diagnostics; P05 documents the Window/enums/loader API and marks Windows/macOS verification pending | Hardware and hosted-CI statements remain open | P05 |
| REPO-001 | Ignores, untrack generated files | plan §4 | DONE | **COMPLETE** | Yes | `git ls-files` shows no `build/` entries; `.gitignore`; P00 clean-tree commit | None | Keep |
| API-001 | Public contract hygiene | plan §4 | DONE | **PARTIALLY COMPLETE** | Yes (41 of 41 headers) | P05 removes GLFW/GL/GLM from public headers; P06 adds GL-free render headers; P07 adds handle/cache/loader headers; P08 adds GL-free 2D headers; P09 adds scene/entity headers; all 41 compile without a platform/graphics include path | Cross-platform ABI compilation and the full OS matrix are not verified | P05, P06, P07, P08, P09 |
| QUAL-001 | Warnings, logging, redundant code | plan §4 | DONE (addendum) | **PARTIALLY COMPLETE** | Yes (P00/P01/P02/P03) | `CMakeLists.txt`; `scripts/format.py`; P01 adds the dedicated format job and acquisition docs; P03 adds `Core/Log`, assertions, and fatal diagnostics | Hosted format enforcement deferred by owner (Q2) | P01 |

### 3.2 Completed items

MEM-001, MEM-002, MEM-003, REPO-001.

### 3.3 Partially completed items

LIFE-001, BUILD-001, TEST-001, PLAT-001, PERF-001, DOC-001, API-001, QUAL-001.

### 3.4 Incomplete and unverified items

- **Incomplete:** CI-001 (never executed). REL-001's licensing criteria are met; its actual release tag remains release work.
- **Unverified in this audit:** INPUT-001, INPUT-002, INPUT-003. The code matches the documented contracts; the deterministic tests are reported passing; they were not re-executed here (L1). **Updated by P00:** those three are now **VERIFIED (deterministic)**; physical devices remain unverified.

### 3.5 Contradictions and obsolete requirements

| # | Contradiction | Where | Resolution |
| --- | --- | --- | --- |
| C1 | Addendum marks PLAT-001 **DONE**, but its acceptance criteria include physical resize, minimize/restore, fullscreen failure, and high-DPI checks, which `docs/release.md:13` still lists as unresolved. | Report addendum vs. plan §4 PLAT-001 vs. `docs/release.md` | Treated as PARTIALLY COMPLETE. **P05 removed the API/loader blockers and added the event/hint plumbing, but the physical checks and three-OS CI remain pending; C1 stays open.** |
| C2 | Addendum marks PERF-001 **DONE**, but acceptance requires raw samples retained in CI artifacts and CI has never run. Published numbers are from the original host, not the addendum host. | Report addendum vs. plan §4 PERF-001 vs. `docs/performance.md:3` | Treated as PARTIALLY COMPLETE. |
| C3 | Addendum marks QUAL-001 **DONE** ("agreed warnings clean on supported compiler"). True for GCC. Clang fails `-Werror`. No document states that GCC is the only supported compiler. | Audit command 5 | PARTIALLY COMPLETE until the supported-compiler list is explicit and enforced. |
| C4 | `docs/development.md:67` says the formatter "is absent here, so the gate is BLOCKED … No formatter pass is claimed"; the addendum and `docs/release.md:5` say the format check passes. | Same working tree | Stale paragraph; fix in P00. |
| C5 | `docs/development.md:69` says CI "has not run remotely"; `docs/release.md:12` says it "has never executed … (billing)". `docs/performance.md:57` says sanitizer correctness "remain[s] BLOCKED"; the addendum says it passes. | Docs | Stale; fix in P00. |
| C6 | Report says "14 public headers". Five of them (`include/Engine/Tests/*.hpp`) contain only comments and `#pragma once`, and are excluded from installation (`CMakeLists.txt:184-185`). | Report summary | Real public surface is 9 headers. Remove the stubs in P00. |
| C7 | Report's final Git state describes branch `dev/production-readiness` at `65db45e` with 151 untracked files. Current state is `main` at `0b77169`; that branch is not among the fetched refs. | Report "Final Git state" vs. `git branch -a` | History moved on (commits `42e734e`, `0b77169`). The report section is historical. |
| C8 | Plan §1 limits scope to "single-window … foundation" and says "No new renderer, ECS, physics, or editor is required". The project's stated ambition (this roadmap's brief) is a 2D/3D engine. | Plan §1 | The original 18 IDs are a **foundation milestone**, not engine completion. This roadmap extends scope explicitly; the original scope statement is superseded for planning purposes, not rewritten. |

**Resolved in Phase 00:** C4 and C5 (stale formatter, CI, and sanitizer paragraphs corrected in `docs/development.md` and `docs/performance.md`) and C6 (the five comment-only headers were deleted; the public surface is now nine headers). C1–C3 remain open. C7 and C8 are historical or planning notes, not defects.

**Obsolete / superseded:** plan §1 and §6 step 1 ("Freebuff GLM 5.3 Flash only", "Hermes verifies") were superseded by plan §10. The `.tools/` local tool tree described in the report no longer exists and is not needed (`docs/development.md:45`).

### 3.6 New defects and debt found by this audit

| # | Finding | Evidence | Severity | Phase |
| --- | --- | --- | --- | --- |
| D1 | Verified fixes are uncommitted; `HEAD` lacks them | `git status`; `git diff --stat` | Critical | P00 |
| D2 | Clang `-Werror` build fails | `src/Engine/Tests/LinearAllocatorTest.cpp:19` (`kTiny` unused) | Low (one line) | P00 |
| D3 | Frame loop busy-spins while minimized or paused: both paths `continue` straight back to `glfwPollEvents` with no wait or swap | `src/Engine/Core/Application.cpp:238-249` (inferred from code; CPU use not measured) | Medium | P04 |
| D4 | Format gate requires exactly clang-format 18; unavailable on rolling-release distributions, so contributors cannot run the gate locally | `scripts/format.py:6,9`; audit command 9 | Low | P01 |
| D5 | Dead files shipped in the source archive: `cmake/HeaderSelfContain.cmake` (unreferenced; lists 9 headers; uses undefined `${STDLIB}` at line 31) and `scripts/validate.py` (unreferenced; writes into `.cursor/evidence`) | Audit command 14 | Low | P00 |
| D6 | Test-only seams live in shipping code and public API: `Memory::InitForTesting` (`Memory.hpp:37`), mutable public static `InputSystem::s_ActiveInputSystem` (`InputSystem.hpp:61`), failure-injection globals in `Backing.hpp:7-8`; the benchmark includes a private header by relative path (`FoundationBench.cpp:1`) | As cited | Medium | P03 |
| D7 | The global memory service is initialised but used by nothing, and its sizes are fixed at 1 MiB and 64 KiB of 64-byte slots | `Memory.cpp:19-20`; audit command 13 | Medium | P03 |
| D8 | Public headers expose GLFW and GLM types and raw GLFW key codes; applications call OpenGL directly | `Gamepad.hpp:16`, `InputSystem.hpp:25`, `Mouse.hpp:19`, `samples/Sandbox/main.cpp:1-3,14` | Medium (blocks backend/platform changes later) | P05 — **code fixed (engine enums/Window/Vec2); cross-platform compile pending** |
| D9 | No OpenGL function loader; relies on `GL_GLEXT_PROTOTYPES` and system `GL/gl.h`. Works on Linux/Mesa only. No `GLFW_OPENGL_FORWARD_COMPAT`, which macOS requires for core profiles | `Application.cpp:1,124-126`; `samples/Sandbox/main.cpp:1-3` | High for portability | P05 — **glad loader + forward-compat/debug hints implemented; macOS verification pending** |
| D10 | No logging, assertion, or crash-diagnostic facility; errors go to `std::cerr`/`fprintf` | `Application.cpp:26,118,142`; `Memory.cpp:16` | Medium | P03 |
| D11 | No fixed-timestep simulation; variable delta capped at 0.25 s | `Application.hpp:22-24`; `Application.cpp:213-223` | High once physics exists | P04 |
| D12 | Redundant CTest registration: `engine-tests-headless` selects all three suites, i.e. the whole suite again | `CMakeLists.txt:128-137` | Low | P00 |
| D13 | No version tag, changelog, or contribution guide | Repository listing | Low | P02 — **closed for changelog/guide/scheme; first tag deferred to release** |

**Closed in Phase 00:** D1 (the working tree was committed in coherent commits and the clean tree was verified), D2 (the unused constant was removed and Clang `-Werror` builds now pass), D5 (both unreferenced helper files and the five stub headers were deleted; the source-archive inventory confirms their absence), and D12 (the duplicate CTest registration was removed; the remaining registration runs all 61 cases).

**Closed in Phase 01:** D4 (clang-format 18 acquisition is documented for apt, pip wheel, uv, and a container; the format gate is one dedicated CI job). Hosted enforcement was deferred by the owner.

**Closed in Phase 02:** D13 for the changelog, contribution guide, PR template, and tagging scheme. The first actual version tag is deliberately excluded from P02; it remains release work.

**Closed in Phase 03:** D6 (test seams moved to `src/Engine/Testing/`, `InitForTesting` and `s_ActiveInputSystem` removed from public headers, the benchmark uses a public diagnostic, and the installed-header check enforces the policy), D7 (allocator sizes in `MemoryConfig`, the linear allocator used as a per-frame scratch arena, and a real run-loop consumer), and D10 (`Core/Log`, `ENGINE_ASSERT`/`ENGINE_VERIFY`, and fatal stack-trace diagnostics; all engine `stderr` output routes through the default sink).

**Closed in Phase 04:** D3 (minimized/paused frames now call `glfwWaitEventsTimeout` instead of spinning) and D11 (the loop now runs a bounded fixed-step accumulator with `FixedUpdate`, interpolation alpha, and a configurable catch-up cap). D4 was closed in P01.

**Phase 05 implementation (verification pending):** D8 and D9 code fixes are in place — public headers expose no platform/graphics/math-library types, the engine enums and `Window` own the API, glad loads GL 3.3, and forward-compatible/debug hints are set. They are not marked fully closed until Windows/macOS compile/tests and the per-OS manual checklist run.

---

## 4. Production Readiness Assessment

**2026-11-18 update:** capabilities now extend through a P25 prototype, with acceptance/delivery gaps and confirmed findings recorded above. Original numeric scorecards below are historical, not a current zero-capability rating or a new production validation. No Gate A/B/C pass is established.

### 4.1 Scoring methodology

Each dimension is scored 0–5 against the scale in the brief, from the evidence in §2–§3. A score describes **what exists and how well it is proven**, not the quality of intent. Dimensions with no implementation score 0 with high confidence. No aggregate percentage is published: 12 of 20 dimensions are 0 because the subsystem is absent, so an average would only restate "foundation only" with false precision. Release blockers (§4.5) override scores.

### 4.2 2D readiness

**Verdict: NOT READY. A 2D engine does not exist yet.** There is no sprite, texture, shader, batcher, tilemap, 2D camera, 2D collision, animation, audio, or UI code. The usable inputs to a future 2D engine are the window/loop, input state, and allocators. Confidence: High.

### 4.3 3D readiness

**Updated P16–P17 verdict: experimental 3D foundation implemented and locally verified.** P14–P17 now provide rendering/import/lighting, Jolt physics and characters, skeletal animation and spatial audio. Production readiness remains unproven: Gate A, prerequisite review/merge, supported-OS hosted execution and Gate B are open. The original audit scorecard below remains historical unless explicitly amended. Confidence: High for local evidence; supported platforms unverified.

**Updated P18–P19 verdict (2026-11-17): 3D vertical slice and developer tools implemented and locally verified; Gate B not passed.** Lantern Yard (`samples/Scene3D`) demonstrates the full 3D stack in a playable, packaged game with deterministic replays and 30-minute soaks, and the optional DevUI overlay, profiler, GPU timer and hot reload are in place with shipping builds verified ImGui-free. Gate B remains open on Gate A, a reference machine and its 16.6 ms budget (the local integrated GPU measures ~30 ms p99), Windows/macOS packages, hosted CI and review/merge (§12.2 record). Confidence: High for local evidence; supported platforms and target hardware unverified.

### 4.4 Dimension-level scorecard

| # | Dimension | Evidence summary | Score | Confidence |
| --- | --- | --- | --- | --- |
| 1 | Core architecture and modularity | Four small modules (Core, Input, Memory, diagnostics) in one static library; clean ownership contracts; singletons for app, input, memory | 2 | High |
| 2 | Build reliability, cross-platform | Target-based CMake, install/export, platform abstraction, and Windows/macOS job definitions; Linux GCC/Clang verified, cross-platform jobs unexecuted | 2 | Medium |
| 3 | Rendering correctness and stability | `glViewport` + `glClear` only | 0 | High |
| 4 | 2D graphics | Absent | 0 | High |
| 5 | 3D graphics | Absent | 0 | High |
| 6 | Physics and collision | Absent | 0 | High |
| 7 | Memory and resource lifecycle | Configurable allocators, frame-arena reset, private test seams, and backing diagnostics (P03); no GPU/asset resource lifecycle exists yet | 3 | High |
| 8 | Scene management and entities | Absent | 0 | High |
| 9 | Input and camera | Input implemented and reportedly tested (3, Medium); no action mapping; cameras absent (0) | 2 | Medium |
| 10 | Animation and audio | Absent | 0 | High |
| 11 | Asset pipeline | Absent | 0 | High |
| 12 | Gameplay APIs and extensibility | Four virtual hooks on `Application` (`Application.hpp:79-82`) | 1 | High |
| 13 | Editor and tools | Absent | 0 | High |
| 14 | Testing and QA | 85 engine cases, asset-handle/cache/path/JSON/fuzz tests, scene lifetime/round-trip/version/transition tests, assertion-death wrapper, real-GLFW lifecycle test, render-core triangle/quad asset image tests, render2d batching/camera/text/debug/tilemap/Tiled-reference/stress tests on llvmpipe, injected-clock/fixed-step tests, failure injection, installed-header check, negative-runner controls; never run in hosted CI | 4 | Medium |
| 15 | Performance and scalability | Allocator/input micro-benchmarks from another host; nothing else measurable | 1 | Low |
| 16 | Error handling and diagnostics | Exceptions with rollback; `Core/Log` levels and sinks, `ENGINE_ASSERT`/`ENGINE_VERIFY`, and fatal stack trace (P03); no crash-dump or signal-handler capture | 3 | High |
| 17 | Documentation and developer experience | Accurate README and contracts; P00 fixed stale paragraphs; P02 adds CONTRIBUTING, CHANGELOG, PR template, release/tag rules; no tutorials or API reference | 2 | High |
| 18 | Packaging and release engineering | Install/export and source archive verified in P00; MIT licence, changelog, contribution rules, dependency policy, and tagging scheme added in P02; no release tag yet | 3 | Medium |
| 19 | Security, dependencies, licensing | MIT licence; documented hybrid dependency policy and inventory; notices copied; pinned CI actions; full-history secret scan with 0 findings (P02) | 3 | High |
| 20 | Maintainability and flexibility | Small, readable; private test seams, diagnostics, engine-owned public API, and isolated platform implementation (P03/P05); cross-platform verification pending | 4 | Medium |

### 4.5 Release-blocking conditions

Independent of scores, none of the following may be true at any release:

1. Work that the release claims is not in the tagged commit. **Addressed in P00:** the working tree is committed on the P00 branch and `git diff --exit-code` is clean; re-check at every tag. B1 is closed by the P00 PR.
2. CI has not passed on the release commit (currently violated — B2). **P01 workflow merged; hosted execution and protection deferred by owner.** The condition remains violated until a hosted run is green.
3. No LICENSE file. **Satisfied by Phase 02:** MIT `LICENSE` and `THIRD_PARTY.md` are present and included in the install and source archive. B3 is closed.
4. A capability named in the README or release notes has no test or demonstration.
5. A known P0 defect is open.

### 4.6 Summary verdicts

| Audience | Verdict | Principal reason |
| --- | --- | --- |
| Current 2D engine | Not ready (absent) | No rendering, physics, assets, audio |
| Current 3D engine | Not ready (absent) | Same, plus no 3D-specific systems |
| Small commercial games | Not ready | Nothing to build a game with; CI inactive |
| Larger / demanding productions | Not ready | As above; no scalability systems of any kind |
| Sustained outside use | Not ready | CI inactive, single platform, unstable API; licensing and secret clearance are now resolved |

---

## 5. Architecture and Design Review

### 5.1 Current architecture

```
samples/Sandbox  ──►  Engine (static lib)
                      ├─ Core/Application   owns window, InputSystem, Memory service; run loop
                      ├─ Input/             InputSystem → Keyboard, Mouse, Gamepad[16]
                      └─ Memory/            Allocator ← LinearAllocator, PoolAllocator; Memory (global)
                      Implementation deps: glfw, OpenGL::GL, vendored glad
EngineTests  ──►  Engine objects + FakePlatform.cpp (link-time GLFW double) + AllocationProbe.cpp
```

Single thread. One `Application` and one `InputSystem` per process, enforced at construction (`Application.cpp:63-66`, `InputSystem.cpp:105-108`). Dependency direction is clean: Core → Input, Core → Memory; Input and Memory are independent.

### 5.2 Strengths worth retaining

| Strength | Evidence | Action |
| --- | --- | --- |
| Exception-safe acquisition with explicit, ordered teardown | `Application.cpp:76-97,177-204` | Retain; extend the same pattern to GPU and asset resources |
| Hook contract (Shutdown runs iff Initialize completed; first exception rethrown after cleanup) | `Application.cpp:272-303` | Retain |
| Held state separated from per-frame edges; explicit `BeginFrame → poll → Update` | `Keyboard.cpp:18-47`; `Application.cpp:226-228` | Retain; feed action mapping from it (P12) |
| Exceptions contained at every C callback boundary | `InputSystem.cpp:18-25` | Retain for all future C callbacks (audio, physics) |
| Allocators with checked arithmetic and validated frees | `LinearAllocator.cpp:32-36`; `PoolAllocator.cpp:99-115` | Retain |
| Failure-injection testing through real allocation sites | `Backing.hpp`; `AllocationProbe.cpp` | Retain the technique; move the seam out of shipping headers (P03) |
| Target-scoped CMake, opt-in sanitizers, fail-fast on shared builds | `CMakeLists.txt:29-34,46-70` | Retain |
| Tests fail on zero selected cases; CI proves failure propagation | `TestMain.cpp:76-83`; `ci.yml:28-30` | Retain |
| Honest documentation of absent features | `README.md:3` | Retain as policy |

### 5.3 Technical weaknesses

| Weakness | Evidence | Recommended design | Benefit | Complexity | Migration risk | Validation |
| --- | --- | --- | --- | --- | --- | --- |
| GLFW and GL types in public API (D8) — **implemented in P05, verification pending** | `Gamepad.hpp:16`, `InputSystem.hpp:25`, `Mouse.hpp:19` | Implemented: engine input enums, `Window`, `Vec2`; platform headers confined to implementation sources | Backend and platform changes stop breaking user code | Medium | Breaking API change; do it before outside users exist | 13 public headers compile without a platform include path (Linux); Windows/macOS compile pending |
| No GL loader, Linux-only headers (D9) — **implemented in P05, verification pending** | `Application.cpp:1` | Implemented: vendored glad 2.0.8, forward-compatible/debug hints, `GL_KHR_debug` logging | Windows and macOS become possible | Small | New vendored file; licence notice | Windows + macOS CI compile; Xvfb smoke still passes |
| Variable-step only (D11) — **closed in P04** | `Application.cpp:213-223` | Implemented: accumulator with fixed `FixedUpdate(dt)`, configurable rate and catch-up cap, `Update(dt)` unchanged, interpolation alpha | Stable, frame-rate-independent physics | Small | Additive hook; no break | Injected-clock tests pass; spiral-of-death cap tested |
| Busy spin when minimized/paused (D3) — **closed in P04** | `Application.cpp:238-249` | Implemented: `glfwWaitEventsTimeout` in those states with clock-baseline reset | No wasted core, less heat on laptops | Small | None | Fake-platform tests assert the wait path and no updates while idle |
| Unused, fixed-size global memory service (D7) — **closed in P03** | `Memory.cpp:19-20` | Implemented: `MemoryConfig` sizes in `Application::Config::memory`, frame-arena reset by the run loop, and a public backing diagnostic | Either useful or gone | Small | Getter semantics | Frame-arena reset and exhaustion tests pass |
| Test seams in shipping API (D6) — **closed in P03** | `Memory.hpp:37`, `InputSystem.hpp:61`, `Backing.hpp:7-8` | Implemented: private `src/Engine/Testing/TestSeams.hpp`, `ENGINE_TESTING` test target, public test APIs removed, installed-header check | Smaller, safer public surface | Small | None for users | Installed headers contain no test symbols |
| No diagnostics (D10) — **closed in P03** | `Application.cpp:26,118` | Implemented: `Core/Log` levels/sinks, `ENGINE_ASSERT`/`ENGINE_VERIFY`, fatal stack trace; no third-party dependency | Shader, asset, and physics errors become reportable | Small | None | Log sink, assertion-death, and route checks pass |
| Link-time fake is the only platform test path | `FakePlatform.cpp` | Keep the fake; add a real-GLFW lifecycle test under Xvfb in CI | Catches driver/GLFW-level teardown faults | Small | CI time | New CTest label `graphics` |
| Singletons for app/input | `Application.cpp:23`; `InputSystem.hpp:61` | Keep for now. GLFW's joystick callback is process-global, and multi-window is not a product requirement | — | — | — | — |

### 5.4 Patterns: retain, strengthen, refactor, replace

- **Retain:** RAII ownership, deleted copies, hook ordering, fake-platform unit tests, target-based CMake.
- **Strengthen:** CI enforcement, compiler matrix, public/private header split, documentation freshness.
- **Refactor:** GLFW exposure (wrap), memory service (configure or remove), frame loop (fixed step + pacing).
- **Replace:** nothing. No existing subsystem needs a rewrite.

### 5.5 Consequential decisions with alternatives

| Decision | Options | Recommendation | Rationale |
| --- | --- | --- | --- |
| Graphics API | (a) OpenGL 3.3 core only; (b) abstract now for Vulkan/Metal; (c) adopt bgfx/SDL_gpu | **(a) with a thin internal render-device layer** | The context code already targets GL 3.3. A platformer and a moderate 3D scene fit comfortably. A multi-backend abstraction before any renderer exists is speculative. The thin layer keeps (b) possible. Caveat: Apple deprecated OpenGL (capped at 4.1); a second backend becomes a real requirement only if macOS is a shipping target (Q4). |
| Dependency acquisition | (a) system packages only (previous policy); (b) vendored sources under `third_party/`; (c) CMake `FetchContent` pinned by hash; (d) vcpkg/Conan | **(b) for small single-file libraries, (c) for larger ones, pinned by commit hash; adopted in P02 (Q3)** | The previous "system packages only" policy could not scale to physics, audio, and import libraries that distributions do not package consistently. `THIRD_PARTY.md` records the policy and per-dependency provenance. |
| Entity model | (a) plain object lists per game; (b) scene graph with inheritance; (c) small in-house sparse-set component store; (d) EnTT | **(c) or (d), decided by ADR in P09**; start with the smallest thing the 2D slice needs | A platformer needs a few hundred entities; a full archetype ECS is not justified by that. Gate C scale would justify (d). Avoid (b): deep inheritance couples rendering and gameplay. |
| 2D physics | (a) custom AABB + tile collision + kinematic controller; (b) Box2D v3; (c) both | **(a) first, (b) optional later** | Platformer feel depends on a hand-tuned kinematic controller, not rigid-body dynamics; (a) is small and fully testable. Box2D is the right answer for general 2D rigid bodies and joints if a game needs them. |
| 3D physics | (a) custom; (b) Jolt Physics; (c) Bullet; (d) PhysX | **(b) Jolt** | Writing a robust 3D rigid-body solver, CCD, and vehicle model is years of work and is not this project's differentiator. Jolt is MIT-licensed, actively maintained, deterministic-capable, and includes character and vehicle support. |
| Audio | (a) custom mixer; (b) miniaudio; (c) OpenAL Soft; (d) FMOD/Wwise | **(b) miniaudio** | Single-file, permissive licence, cross-platform, includes decoding and a mixing graph. |
| Level editing for Gate A | (a) custom editor; (b) import Tiled maps; (c) LDtk | **(b) Tiled JSON import**; custom editor deferred to P19 | An editor is a product in itself; Gate A needs levels, not an editor. |
| Scripting | (a) none (C++ only); (b) Lua; (c) C# / other | **(b) Lua approved in P21 (Q6), 2026-11-17** | Actual LanternGame.cpp Release compile: median 4.473 s (compile only); staged Lua fixture reload 0.045205 ms. Workload/conditions are retained in P21 evidence. ADR 0009 records scope and limits. |

---

## 6. Feature and Capability Gap Analysis

Classification: **F** = required for a production-ready foundation; **2D** = required for polished 2D platformers; **3D** = required for conventional 3D games; **ADV** = required for large-scale sandbox games; **OPT** = optional / long-term.

### 6.1 Core engine

| Capability | State | Class | Phase |
| --- | --- | --- | --- |
| Application lifecycle, teardown | Implemented; fake-tested | F | P00 re-verify |
| Fixed-timestep simulation + interpolation | Implemented: `FixedUpdate`, configurable rate/catch-up, `GetInterpolationAlpha()` (P04) | F | P04 |
| Frame pacing when idle/minimized | Fixed: `glfwWaitEventsTimeout` and optional vsync-off limiter (P04) | F | P04 |
| Logging, assertions, error channel | Implemented: `Core/Log` levels/sink and `ENGINE_ASSERT`/`ENGINE_VERIFY` (P03) | F | P03 |
| Crash diagnostics (stack trace on fatal error) | Basic fatal stack trace where `execinfo.h` exists; no crash dump (P03) | F | P03 |
| Configurable memory budgets, frame arena | `MemoryConfig` sizes in `Application::Config`; linear frame arena cleared each frame (P03) | F | P03 |
| Event/message dispatch (resize, focus, device) | Implemented for window resize/framebuffer/focus/close/content-scale through `OnWindowEvent()` (P05); device events remain polled | 2D | P05 verification |
| Job system / multithreading | P20 bounded FIFO CPU pool, future errors/draining shutdown; scene/render remain confined | ADV | P20 |
| Windows / macOS support | Platform abstraction and CI job definitions added (P05); jobs not executed | F for outside use | P05 verification |

### 6.2 2D rendering

| Capability | State | Class | Phase |
| --- | --- | --- | --- |
| Shaders, buffers, textures, framebuffers with error reporting | Implemented: RAII resources, layouts, draw/state API, shader/GL diagnostics, counters (P06) | F | P06 |
| Sprite batching, atlases, blending, sorting layers | Implemented: SpriteBatch layer/texture/blend groups, tint/flip/rotation, TextureAtlas (P08) | 2D | P08 |
| Tilemap rendering | Chunked static TilemapRenderer with Tiled JSON import (P08) | 2D | P08 |
| Text rendering | Built-in bitmap font atlas + TextRenderer (P08) | 2D | P08 |
| 2D camera, virtual resolution, pixel-perfect scaling | Camera2D virtual resolution with integer/fractional aspect-fit policy (P08) | 2D | P08 |
| Debug draw (lines, boxes) | DebugDraw lines, rectangles, text through SpriteBatch (P08) | 2D | P08 |
| Particles / simple effects | P12 fixed-capacity seeded ParticleEmitter; used by Lumen Leap | 2D | P12 |

### 6.3 3D rendering

| Capability | State | Class | Phase |
| --- | --- | --- | --- |
| Mesh, depth, perspective camera, materials | P14 implemented and locally verified; hosted/Gate A acceptance open | 3D | P14 |
| Model import (glTF 2.0) | P14 bounded static triangle glTF/GLB import; exact supported subset documented | 3D | P14 |
| Direct lighting, PBR materials, sRGB/HDR pipeline | P14 GGX forward PBR and linear/HDR pipeline; independent CPU references pass | 3D | P14–P15 |
| Shadows, skybox/IBL, tone mapping, post-processing | P14–P15 implemented; local bias/image checks pass; hosted OS/driver checks open | 3D | P15 |
| Frustum culling, draw-call and GPU timing | P15 implemented; culling/draw counts, instancing and asynchronous timing tested | 3D | P15 |
| Reflections, clustered/deferred lighting, GI approximations | P24 CPU-clustered forward, SSR/probes and SSAO present; deferred/GI not implemented; AUD-03 fixed in the completion pass; per-feature budgets unapproved | ADV | P24 |
| LOD, occlusion, instancing at scale, terrain | P22 LOD/heightfields/static HLOD plus P24 conservative CPU occlusion and existing instancing; acceptance remains qualified | ADV | P22 |

### 6.4 Physics

| Capability | State | Class | Phase |
| --- | --- | --- | --- |
| Fixed-step integration | P04 accumulator plus explicit fixed-step Physics2D/Physics3D worlds; same-platform regression/replay evidence | F | P04, P10, P16 |
| 2D AABB/tile collision, layers, triggers, queries | P10 implemented and locally verified; hosted acceptance open | 2D | P10 |
| 2D kinematic character controller (grounding, one-way platforms, coyote time, jump buffering) | P10 implemented and locally verified; slopes deferred by ADR 0002 | 2D | P10 |
| 2D rigid bodies, joints | Deferred by ADR 0002 (Box2D later when required) | OPT for platformers | P10 (decision) |
| 3D rigid bodies, colliders, constraints, CCD, queries | P16 implemented/locally verified; Jolt 5.6.0 | 3D | P16 |
| 3D character controller | P16 capsule stairs/slopes/jump/platform carry verified locally | 3D | P16 |
| Vehicles, suspension | P23 Jolt wheeled constraints, input/wheels/interpolation/CCD; regression tests present and locally exercised | ADV | P23 |

### 6.5 Animation

| Capability | State | Class | Phase |
| --- | --- | --- | --- |
| Sprite-sheet animation, state machine | P12 SpriteAnimator and parameter/trigger state machine; slice integration and tests | 2D | P12 |
| Skeletal animation, skinning, blending, state machines | P17 implemented/locally verified; 100-character count recorded | 3D | P17 |
| IK, root motion, animation layers | P17 optional translation root motion and P23 two-bone/foot IK present; additive layers remain unimplemented/future | ADV | P17 (root), P23–P24 |

### 6.6 Assets

| Capability | State | Class | Phase |
| --- | --- | --- | --- |
| Asset root / path resolution, typed handles, cache, lifetime | Implemented: root resolution, sanitisation, generational handles, refcount/unload, zero-live shutdown (P07) | F | P07 |
| Image, shader, font, audio, map loaders | PNG/JPEG, text/shader source, JSON, Tiled map, and built-in bitmap font (P08); WAV/OGG/MP3 added by P11 | 2D | P07, P08, P11 |
| Model/material import | P14 static glTF/GLB meshes/materials/images/hierarchy implemented; subset/limits documented | 3D | P14 |
| Hot reload | P19: `AssetManager::Reload` in place (text/JSON/texture/audio), polling `HotReloader`, `WatchShader`, `WatchScene`; GL round-trip and leak tests | OPT (high DX value) | P19 |
| Offline cooking, packed archives | P22 deterministic cooker, bounded versioned packed archives and generated terrain cells | 3D / release | P13 (basic pack), P22 |
| Async/background loading, streaming | P20 CPU decode/owner GPU commits; P22 bounded cell streaming volumes, reservations and telemetry | ADV | P20, P22 |

### 6.7 Gameplay

| Capability | State | Class | Phase |
| --- | --- | --- | --- |
| Entity/component model, scene load/save, transitions | Implemented: sparse-set entities/components, versioned JSON, transactional SceneManager (P09) | 2D | P09 |
| Input action mapping and rebinding | P12 ActionMap, dead zones, runtime rebinding, binding persistence and ActionLatch/Recording | 2D | P12 |
| Game-state stack (menu, play, pause) | P12 deferred GameStateStack with overlays/blocking; used in both slices | 2D | P12 |
| Save/load, checkpoints | P12 versioned checksummed atomic saves, backup/recovery and CheckpointTracker; failure-path tests | 2D | P12 |
| Camera follow, bounds, transitions | P12 dead-zone follow, smoothing/bounds/transitions; 3D sample cameras also present | 2D | P12 |
| Event system for gameplay | Typed EventBus with safe dispatch/unsubscribe (P09) | 2D | P09 |
| Scripting | P21 owner-approved capped Lua with scene/input/audio/physics/read bindings and staged reload | OPT | P21 |
| AI navigation, behaviours | P23 tiled Recast/Detour/crowd, behaviour trees and traffic LOD present; AUD-01 fixed (`c9c4cf9`) | ADV | P23 |

### 6.8 Audio and UI

| Capability | State | Class | Phase |
| --- | --- | --- | --- |
| Sound effects, music streaming, buses, volume | P11 implemented (incremental compressed-memory music); per-OS audible checks open | 2D | P11 |
| 3D spatial audio, environmental effects | P16 spatial voices plus P24 atomic reverb-zone/occlusion/filter nodes and physics-ray occlusion; physical OS acceptance open | 3D / ADV | P16 (basic), P24 |
| In-game UI (HUD, menus, focus navigation) | P12 `UI::Canvas`/`UIRenderer` implemented; used by both slices | 2D | P12 |
| Developer UI (overlay, inspectors) | P19 optional `GameEngine::DevUI` (Dear ImGui v1.91.9b, `ENGINE_BUILD_DEVUI`, default OFF, not installed) | F for productivity | P19 |

### 6.9 Editor and tools

| Capability | State | Class | Phase |
| --- | --- | --- | --- |
| Frame/CPU/GPU profiler overlay, log console | P19: `Profiler` scopes, `Render::GpuTimer`, `Log::History`; DevUI performance and log panels | 2D | P19 |
| Scene inspector, entity editing, save | P19 DevUI inspector (built-in components, add/destroy, Save); edits and saves the Lantern Yard level (Gate B8 test) | 3D | P19 |
| Level editor | Absent; substitute Tiled import | OPT | P19+ |

### 6.10 Advanced world systems

P20/P22 implement jobs, async assets, partition/streaming, LOD/HLOD, terrain and rebasing. P23–P25 now add vehicles, navigation/crowd/traffic LOD, behaviour trees, IK, time of day/weather, advanced lighting/audio and the OpenWorld prototype. These are present in the current feature tree, not merged into main. AUD-01–06, final snapshot validation, performance agreements and Gate C acceptance remain open. *Completion pass:* AUD-01–05 are fixed or addressed locally; performance agreements, hosted/OS validation and Gate C remain open.

### 6.11 Quality and release infrastructure

| Capability | State | Class | Phase |
| --- | --- | --- | --- |
| Committed, reviewable baseline | P00 baseline merged; main includes P00–P09; later PRs (#11–#16 and the P23–P25 [draft PR #17](https://github.com/NovrusShehaj/2D-3D-GameEngine/pull/17)) are unmerged | F | P00 |
| CI executing on every PR | Workflow merged (P01); hosted execution deferred by owner (B2) | F | P01 |
| Multi-compiler / multi-OS matrix | GCC + Clang on Linux verified; Windows/macOS jobs defined but unexecuted (P05) | F | P05 |
| Licence, notices, changelog, tags | MIT licence, THIRD_PARTY policy/inventory, notices, CHANGELOG, CONTRIBUTING, PR template, and tagging scheme present (P02); first tag deferred to release | F | P02/release |
| Rendering regression tests (image comparison) | Triangle/textured-quad, 2D sprite/text/debug/tilemap, and Tiled reference tests with tolerance; llvmpipe locally; hosted CI unexecuted (P06/P08) | 2D | P06, P08 |
| Physics regression tests | P10 deterministic regression suite and local baselines; CI baseline open | 2D | P10 |
| Game packaging (binary + assets) | Historical Linux Platformer2D/Scene3D package proof; OpenWorld package, install (82 headers) and source candidate verified locally at the P23–P25 final head | 2D / 3D | P13, P18, P25 |
| Performance regression tracking | CPU/GPU profiler/timers, frame CSVs and several baselines; CI definitions exist but no hosted acceptance; Gate A/B/C budgets still incomplete | 2D / 3D / ADV | P13, P18–P25 |

---

## 7. Risk Register and Technical Debt

Severity: Critical / High / Medium / Low.

| # | Risk | Severity | Impact | Evidence | Mitigation | Phase |
| --- | --- | --- | --- | --- | --- | --- |
| R1 | Loss or divergence of uncommitted verified work | Critical | Sanitizer fix, format pass, script fix lost; CI would test stale code | `git status` | Commit on a P00 branch immediately, with full re-verification logs | P00 |
| R2 | No executing CI | Critical | Every later phase merges unprotected | `gh run view` | P01 workflow is merged and locally validated; hosted execution/protection deferred by owner. Fix Q2, then make checks required. | P01 |
| R3 | No licence | Critical | No lawful external use; third-party contribution impossible | No `LICENSE` | **Resolved in P02:** MIT licence, attribution policy, install/source-archive inclusion; final distribution review remains | P02 |
| R4 | Scope expectation gap: name and ambition far exceed code | High | Planning and communication errors; premature "production-ready" claims | §4 scorecard | Gate-based claims only; README maturity statement stays accurate each phase | All |
| R5 | Reported results without retained evidence | High | False confidence in 27 tests and packaging checks | L2 | P00 re-runs everything and stores logs; afterwards CI artifacts are the evidence | P00, P01 |
| R6 | Single platform/compiler | High | Late, expensive portability work once a renderer exists | D2, D9; `ci.yml:7` | P05 platform abstraction and Windows/macOS jobs are implemented; cross-platform execution remains pending | P05 |
| R7 | GLFW/GL leakage into public API | Medium | Every game written against the engine breaks when the backend changes | D8 | **Resolved in code by P05/P06:** public headers contain no platform/graphics types; 20 headers compile without the platform/graphics include path | P05, P06 |
| R8 | Dependency policy cannot support needed libraries | Medium | Stalls P06 onwards | `README.md:9` | Decide policy in P02; implement in P05 | P02, P05 |
| R9 | No fixed timestep | High (latent) | Unstable, frame-rate-dependent physics | D11 | **Resolved in P04:** fixed-step accumulator with bounded catch-up and interpolation alpha | P04 |
| R10 | Rendering tests need a GPU in CI | Medium | Renderer regressions undetected | — | Mesa llvmpipe under Xvfb with tolerance-based image comparison; P06/P08 implemented and locally verified; hosted graphics job still unexecuted (B2) | P06, P08 |
| R11 | Phase PRs grow too large | Medium | Unreviewable changes | Size of P08, P14, P22 | Sub-PR rule in §11.6 | All |
| R12 | Custom-solution temptation (physics, audio, ECS) | Medium | Years spent on non-differentiating code | §5.5 | Integrate proven libraries; ADR for each | P09–P16 |
| R13 | Gate C ambition vs. capacity | High | Indefinite schedule | Team size unknown (Q7) | Gate C explicitly decoupled from production readiness | P20+ |
| R14 | Benchmarks not comparable across hosts | Low | Misleading performance claims | L5 | Same-runner comparison only; no cross-host claims | P01, P13 |
| R15 | OpenGL deprecation on macOS | Medium | macOS support fragile long-term | §5.5 | Thin device layer keeps a second backend possible; decide target platforms (Q4) | P05, P24 |
| R16 | Stale documentation | Low | Contributors misled | C4, C5 | Fix in P00; docs updated in every phase PR | P00 |

Technical debt items are D1–D13 in §3.6. Phase 00 closed R1 and R16; Phase 02 closed R3; Phase 03 closed D6, D7, and D10; Phase 04 closed R9 and D3/D11; Phase 05 removes the public API leakage (R7) but R6 remains until Windows/macOS execution. R5 is reduced: local logs for every phase are retained under `.agents/evidence/`, but CI artifact retention remains P01.

---

### 7.1 Current audit findings — 2026-11-18

Original D/R records retain their historical closure; new work has new findings. Reproductions and scope are in the [audit report](evidence/roadmap-audit-2026-11-18/README.md).

| ID | Priority / phase | Finding | Closure requirement |
| --- | --- | --- | --- |
| AUD-01 | P1 / P23, P25 | Cancelled/replaced nav jobs escape maxPending accounting; rejected requests ignored by sandbox | Retire/count work until complete, bound geometry/reservations, handle rejection, add churn regression |
| AUD-02 | P1 / P25 | Nav publication time/payloads omitted from streaming budget; settling reports last sub-update | Aggregate complete streaming work/bytes, then strict full sandbox capture |
| AUD-03 | P2 / P24 | Infinite FOV reaches NaN-to-int UB in public light-cluster API | Finite/range validation and negative-input sanitizer tests |
| AUD-04 | P1 acceptance / P25 | Older 2h log has one lap, no RSS samples and stale source identity | Stable final binary/source; genuine repeated driving/walking laps with comparable resources and populated telemetry |
| AUD-05 | Acceptance / P23–P25 | No final-head full matrix, package or current soak proof; tree changing and unpublished | Freeze/test final snapshot; complete docs/package evidence; publish/review when authorized |
| AUD-06 | Qualification / P23–P25 | External Clang warning, unapproved P24/agent budgets and open hosted/platform gates | Resolve/document warning; agree targets; execute CI/OS/review acceptance |

**Status after the P23–P25 completion pass:** AUD-01–03 fixed; AUD-04 and AUD-05 addressed locally; AUD-06 partially addressed (warning scoped; targets and hosted/OS acceptance open). See [the record](#post-audit-p23p25-completion-pass--2026-11-18).

## 8. Target Capability Tiers

| Tier | Meaning | Demonstrated by | Phases |
| --- | --- | --- | --- |
| **T0 Foundation** | Reliable, licensed, CI-protected, portable core: window, loop with fixed step, input, memory, diagnostics | CI green on Linux/Windows/macOS; tagged 0.2.0 foundation release | P00–P05 |
| **T1 Production-ready 2D foundation** (Gate A) | Rendering core, assets, sprites/tilemaps/text, scene + serialization, 2D collision and character controller, audio, input actions, UI, packaging | Polished 2D platformer vertical slice | P06–P13 |
| **T2 Professional 2D platformer capability** | T1 plus developer tools, hot reload, particles, richer animation, optional rigid bodies | A full multi-level game by a team other than the engine author | P19, parts of P10/P12 follow-ups |
| **T3 Production-ready 3D foundation** (Gate B) | Mesh/material/lighting/shadows, glTF import, 3D physics and character controller, skeletal animation, 3D audio, inspector | Representative interactive 3D scene | P14–P19 |
| **T4 Advanced 3D sandbox capability** (Gate C) | Job system, async streaming, world partition, LOD/terrain, vehicles, navigation and AI, advanced lighting, large entity counts | Streaming open-world prototype | P20–P25 |
| **T5 Optional extensions** | P21 Lua now implemented; second graphics backend, networking, full level editor and console platforms remain future options | Lua binding/reload regression | P21 locally complete; beyond P21 not approved/scheduled |

A T0 or T1 engine must not be described as GTA-scale capable. T4 is a multi-phase research-and-engineering programme whose feasibility depends on team size (Q7).

**Engine vs. sample vs. game:** reusable systems (renderer, physics integration, asset cache) live in the engine library. Reference behaviours with tunable parameters (platformer character controller, follow camera) live in an optional `Engine/Gameplay` module. Level content, enemy logic, and game rules live in `samples/` and are never linked into the engine.

---

## 9. Recommended Target Architecture

### 9.1 Engine structure

```
Engine/
  Core/        Application, Time (fixed step), Log, Assert, Events, Config        [exists: Application, Log, Assert, Config]
  Platform/    Window, GL context, GLFW backend (private)                         [extract from Core/Input]
  Memory/      Allocators, frame arena, budgets                                   [exists: allocators, frame arena, MemoryConfig]
  Input/       Device state (exists) → ActionMap (new)                            [exists + extend]
  Math/        GLM re-exports, Transform2D/3D, Rect, AABB, Camera maths           [new, thin]
  Render/      RenderDevice (GL 3.3): Shader, Buffer, Texture, Framebuffer, state [new]
  Render2D/    SpriteBatch, Tilemap, Text, DebugDraw, Camera2D                    [new]
  Render3D/    Mesh, Material, Lights, Shadows, PostFx, Camera3D                  [new]
  Assets/      AssetRoot, handles, cache, loaders                                 [new]
  Scene/       Entities, components, serialization, scene manager                 [new]
  Physics2D/   Collision world, queries, kinematic controller                     [new]
  Physics3D/   Jolt integration, queries, character                               [new]
  Audio/       miniaudio integration, buses                                       [new]
  Animation/   Sprite animation; skeletal animation                               [new]
  UI/          Game UI; DevUI (Dear ImGui, optional target)                       [new]
  Gameplay/    Optional reference behaviours                                      [new]
tools/         Asset packer, later editor                                         [new]
samples/       Sandbox, Platformer2D (Gate A), Scene3D (Gate B), OpenWorld (Gate C)
```

Build as separate CMake targets (`GameEngine::Core`, `::Render`, `::Physics2D`, …) with `GameEngine::Engine` as an umbrella, so a 2D game does not link 3D physics.

### 9.2 Subsystem responsibilities and integration boundaries

| Boundary | Rule |
| --- | --- |
| Platform ↔ everything | Only `Platform/` includes GLFW. Public headers use engine types. |
| Render ↔ Render2D/3D | Render2D/3D issue draw data through `RenderDevice`; no raw GL outside `Render/`. |
| Simulation ↔ rendering | `FixedUpdate(dt)` mutates simulation state; `Render(alpha)` reads interpolated state. Rendering never mutates simulation. |
| Physics ↔ scene | Physics owns bodies; scene components hold handles. Transforms are written back once per fixed step. |
| Assets ↔ consumers | Consumers hold typed handles; the cache owns CPU and GPU resources and releases GPU objects on the main thread while the context is alive (same ordering discipline as `Application::DestroyWindow`). |
| Input ↔ gameplay | Gameplay reads actions, not keys. Device state remains available for tools. |
| Engine ↔ tests | Test seams are compiled only into test targets; the installed-header check enforces that no test symbol ships. |
| Engine ↔ editor | Tools use the same scene/asset data model through public APIs; no editor-only data paths. |

**Shared between 2D and 3D:** Core, Platform, Memory, Input, Render device, Assets, Scene, Audio, UI. **Deliberately separate:** Render2D vs. Render3D and Physics2D vs. Physics3D — the algorithms, data, and third-party libraries differ, and a combined abstraction would serve neither well.

### 9.3 API and compatibility strategy

- Semantic versioning. `0.x` permits breaking changes with a changelog entry and migration note. `1.0.0` is declared at Gate A at the earliest.
- `SameMajorVersion` package compatibility already configured (`CMakeLists.txt:192-195`); change to `SameMinorVersion` while in `0.x`.
- Serialized scenes and saves carry a format version from their first commit (P09); loaders must accept the previous version or fail with a clear message.
- Static linking only until a symbol-export policy exists (current behaviour, `CMakeLists.txt:29-34`).

### 9.4 Incremental migration approach

1. Extract `Platform/Window` from `Application` without behaviour change (existing fake-platform tests are the safety net).
2. Introduce engine input enums with value-compatible mapping; keep GLFW-coded overloads deprecated for one minor version.
3. Add `FixedUpdate` as a new virtual with an empty default; existing `Update`/`Render` users are unaffected.
4. Add new modules as new targets; never grow the existing three by absorption.

No existing module is rewritten.

---

## 10. Implementation Roadmap

### 10.1 Prioritization rationale

Ordering criteria, in order of weight: (1) production-blocking severity, (2) dependency position, (3) architectural risk if deferred, (4) regression risk, (5) developer impact, (6) effect on 2D then 3D capability, (7) complexity, (8) maintainability.

- **P0** — blocks trustworthy development of anything else (P00–P02).
- **P1** — required for Gate A (P03–P13).
- **P2** — required for Gate B (P14–P19).
- **P3** — advanced or optional (P20–P25).

Baseline, CI, and licence come first because every later phase depends on reviewable, protected, lawful commits. Portability (P05) precedes the renderer (P06) because retrofitting a loader and window abstraction under an existing renderer is more expensive than doing it under `glClear`. Fixed timestep (P04) precedes all physics. 2D precedes 3D because it exercises the same shared systems (device, assets, scene, audio) with far less surface, giving an early end-to-end vertical slice.

### 10.2 Dependency order

```
P00 ─► P01 ─► P03 ─► P04 ─► P05 ─► P06 ─► P07 ─► P08 ─► P09 ─► P10 ─► P12 ─► P13 (Gate A)
        │                                   └────► P11 ───────────────┘
P02 ────┘ (parallel; must merge before any release tag)
P13 ─► P14 ─► P15 ─► P16 ─► P17 ─► P18 (Gate B)
P08 ─► P19 (tools; may start after P08, required before P18)
P18 ─► P20 ─► P22 ─► P23 ─► P24 ─► P25 (Gate C)        P21 optional, any time after P09
```

### 10.3 Standard requirements for every phase

Each phase specification below lists only what is specific to it. All phases additionally require the delivery process in §11 (dedicated published branch, one PR, CI green, review, docs, status update) and the phase-level definition of done in §14.1.

---

### Phase 00 — Baseline capture and repository integrity

- **Objective:** make the committed repository equal to the verified state, with retained evidence. **Priority:** P0. **Class:** production-critical.
- **Current state:** 40 modified files uncommitted on `main` (D1). Clang warning (D2). Stale docs (C4, C5). Dead files (D5). Stub test headers (C6). Duplicate CTest entry (D12). 27 tests not re-verified (L1).
- **Scope:**
  1. Install CMake ≥ 3.21, GLFW, GLM, and clang-format 18 on the working host (owner authorisation needed; nothing was installed during the audit).
  2. Review the working-tree diff; commit it in coherent commits (formatting separate from behaviour).
  3. Remove unused `kTiny` (`LinearAllocatorTest.cpp:19`).
  4. Delete `cmake/HeaderSelfContain.cmake`, `scripts/validate.py`, and `include/Engine/Tests/*.hpp`; update the `#include`s in the five test sources.
  5. Remove the duplicate `engine-tests-headless` registration or make it a true subset.
  6. Correct `docs/development.md:67,69` and `docs/performance.md:57`.
  7. Re-run and store logs for: Debug, Release, ASan+UBSan builds and CTest; negative runner checks; install + relocated consumer; source archive build; 120-frame Sandbox smoke; format check.
  8. Decide planning-document location (Q1) and update `README.md:57`.
- **Excluded:** any behavioural engine change; new features.
- **Dependencies:** none. Needs owner authorisation to install build dependencies.
- **Sequence:** 1 → 7 (verify before committing) → 2 → 3–6 → 7 again on the final commit → 8.
- **Verification:** all 61 cases pass in three configurations with GCC; the same suite builds warning-free with Clang; `git status` clean after commit; logs stored under an agreed evidence path.
- **Acceptance (pass/fail):** `ctest --no-tests=error` exits 0 in Debug, Release, Sanitize; `EngineTests --intentional-failure` exits 1; `--filter=nonexistent-test` exits 3; consumer binary exits 0; Sandbox `--frames 120` exits 0 on a machine with a display; `git diff --exit-code` is clean; the deleted helper names appear nowhere in live build or source files (the audit and planning records in `.agents/` and `.cursor/` retain them by design).
- **Completion:** PR merged; `main` contains the verified code; this roadmap's §3.1 "Re-run" column can be set to Yes for all rows.
- **Delivery:** branch `feat/production-readiness-p00-baseline`, published, one PR. CI is not yet available (P01), so the PR must attach the local logs.
- **Risk/effort:** Small. Risk: re-verification exposes a failure the addendum missed — treat as a finding, fix in this phase only if trivial, otherwise open a follow-up.
- **Status (2026-11-15):** **COMPLETE** on `feat/production-readiness-p00-baseline`; [PR #1](https://github.com/NovrusShehaj/2D-3D-GameEngine/pull/1) is merged into `main`. The PR's CI jobs never started for the pre-existing billing reason (B2); local logs were attached as the evidence. The scope items below were implemented, then the full matrix was re-run on the final tree.

#### P00 execution record

| Scope item | Result |
| --- | --- |
| 1. Toolchain | CMake 4.5.0, GLFW 3.4.0 (X11 backend), GLM 1.0.1, and clang-format 18.1.8 installed user-level; no system package or global configuration was changed. |
| 2. Working-tree commits | Split into `style:` (clang-format only), `fix(tests):` (allocation probe), `fix(scripts):` (clean-tree archive), `build:` (dead files, duplicate CTest, `kTiny`), and `docs:` commits. |
| 3. `kTiny` | Removed from `LinearAllocatorTest.cpp`; Clang Debug and Clang ASan+UBSan builds pass with `-Werror`. |
| 4. Dead files | `cmake/HeaderSelfContain.cmake`, `scripts/validate.py`, and the five `include/Engine/Tests/*.hpp` stubs deleted; the five test-source includes removed. Installed and archived header surfaces contain nine headers. |
| 5. Duplicate CTest entry | `engine-tests-headless` removed; one `engine-tests` registration runs all 61 cases with the 30-second timeout. |
| 6. Stale docs | `docs/development.md:67,69` and `docs/performance.md:57` corrected; `docs/release.md` updated to nine headers and one registration. |
| 7. Re-verification | Debug, Release, and ASan+UBSan pass with GCC; Debug and ASan+UBSan pass with Clang `-Werror`; negative controls return 1 and 3; relocated consumer runs; source archive builds and tests; 120-frame real-display smoke exits 0 at ~59.4 FPS; five benchmark runs complete; format check exits 0. Logs: [`.agents/evidence/p00/`](evidence/p00/README.md). |
| 8. Planning-document location | Q1 adopted: the roadmap stays in `.agents/`; the original documents stay in `.cursor/`; `README.md` cross-links both. |

| Acceptance check | Result | Evidence |
| --- | --- | --- |
| `ctest --no-tests=error` in Debug, Release, Sanitize | exit 0 in all three | `debug-ctest.log`, `release-ctest.log`, `sanitize-ctest.log` |
| `EngineTests --intentional-failure` | exit 1 | `negative-intentional-failure.log` |
| `EngineTests --filter=nonexistent-test` | exit 3 | `negative-nonexistent-filter.log` |
| Relocated consumer binary | exit 0 | `consumer-run.log` |
| Sandbox `--frames 120` on a machine with a display | exit 0, 120 frames | `sandbox-120-frames.log` |
| `git diff --exit-code` after the final commit | clean (re-checked before publication) | branch tip |
| Removed-file references outside audit/planning records | no matches | `live-reference-check.log` |
| 61 cases in three configurations with GCC | 61/61 in each | `debug-test-cases.log`, `release-test-cases.log`, `sanitize-test-cases.log` |
| Same suite warning-free with Clang | pass with `-Werror` | `clang-build.log`, `clang-sanitize-build.log` |

### Phase 01 — CI activation and toolchain matrix

- **Objective:** every PR is automatically built, tested, and sanitized. **Priority:** P0. **Class:** production-critical.
- **Current state:** workflow exists (`.github/workflows/ci.yml`); zero jobs ever started (billing). GCC only. Format pinned to one clang-format version (D4). No release test preset.
- **Scope:**
  1. Owner resolves GitHub Actions billing, or selects an alternative (public-repository free minutes, self-hosted runner, another CI service) — Q2.
  2. Get the existing matrix green without weakening any check.
  3. Add a Clang job (Debug + Sanitize).
  4. Move the format step to one dedicated job; document how to obtain clang-format 18 (pip `clang-format==18.*` wheel or container) for local use.
  5. Add `release` and CI test presets; add CTest labels `unit` and `graphics`.
  6. Add a real-GLFW lifecycle test (create/destroy window 100 times) under Xvfb, labelled `graphics`.
  7. Upload benchmark CSVs as artifacts (closes PERF-001's CI criterion).
  8. Enable branch protection: required checks and one review (Q8).
- **Excluded:** Windows/macOS jobs (P05); performance gating.
- **Dependencies:** P00. External: billing/runner decision.
- **Sequence:** 1 → 2 → 3 → 4 → 5 → 6 → 7 → 8.
- **Verification:** a deliberately failing test on a throwaway branch turns the PR red; a deliberately misformatted file turns the format job red; artifacts downloadable.
- **Acceptance:** all jobs green on the PR's head commit; required checks configured on `main`; negative controls demonstrated and linked in the PR.
- **Completion:** CI-001, TEST-001, PERF-001 (CI-artifact criterion) and QUAL-001 acceptance met; statuses updated.
- **Delivery:** branch `feat/production-readiness-p01-ci`, published, one PR; this PR's own CI run is the evidence.
- **Risk/effort:** Small–Medium. Risk: Ubuntu package versions differ from the development host (GLFW 3.3 vs. 3.4+, GLM) — fix code, do not skip jobs.
- **Status (2026-11-15):** **workflow/toolchain COMPLETE and merged** through [PR #2](https://github.com/NovrusShehaj/2D-3D-GameEngine/pull/2). **Hosted CI activation and branch protection were deferred by explicit owner instruction**; every GitHub Actions job still fails before starting for the billing reason (B2). The phase's local matrix is the evidence; the hosted acceptance criteria remain unsatisfied. Local evidence: [`.agents/evidence/p01/`](evidence/p01/README.md).

#### P01 execution record

| Scope item | Result |
| --- | --- |
| 1. Billing / runner (Q2) | Deferred by owner; no hosted runner is available. |
| 2. Existing matrix green | Workflow reworked and locally reproduced; hosted run not executed. |
| 3. Clang job | `clang (Debug|Sanitize)` jobs and Clang presets merged; both local configurations pass with `-Werror` and zero warnings. |
| 4. Dedicated format job | One `format` job using the exact clang-format 18.1.8 wheel; local gate exits 0. D4 closed. |
| 5. Presets and labels | `release` and `ci-*` test presets merged; `engine-tests` and `engine-assertion-failure` labelled `unit`; `graphics-window-lifecycle` labelled `graphics`. |
| 6. Real-GLFW lifecycle test | `tests/graphics/WindowLifecycle.cpp` creates/destroys a real Application 100 times; passes locally in Debug, Release, Sanitize, and both Clang configurations; headless exit 77 is a CTest skip. |
| 7. Benchmark artifacts | `foundation-benchmark-csv` upload step merged; five local CSV runs retained. Hosted upload not executed. |
| 8. Branch protection | Deferred by owner; required checks are not configured while hosted CI is inactive. |

| Acceptance check | Result | Evidence |
| --- | --- | --- |
| All jobs green on the PR head commit | **not met** — hosted jobs never start (B2) | `.agents/evidence/p01/ci-blocked.log` |
| Required checks configured on `main` | **deferred by owner** | branch protection unchanged |
| Negative controls demonstrated | local `--intentional-failure` exit 1 and `--filter=nonexistent-test` exit 3; hosted red/format-red runs not executed | `.agents/evidence/p01/negative-*.log` |
| Artifacts downloadable | not verified hosted; local benchmark CSVs retained | `.agents/evidence/p01/benchmark-*.csv` |
| Local GCC/Clang matrices and lifecycle test | pass | `.agents/evidence/p01/*-ctest.log` |

P01's **CI activation** objective and branch protection are **not complete**. The workflow/toolchain portion is merged under the owner's documented deferral, and release gate §4.5 condition 2 remains open.

### Phase 02 — Licensing, dependency policy, and release hygiene

- **Objective:** make the repository lawfully usable and releasable. **Priority:** P0 (owner-blocked; runs in parallel). **Class:** production-critical.
- **Current state:** no `LICENSE` (B3); notices for GLFW/GLM/Khronos copied to `docs/dependency-notices/`; no changelog, tag, or contribution guide (D13); dependency policy is system-packages-only; no secret scan (L4).
- **Scope:** owner chooses a licence (Q5); add `LICENSE`, update `README.md:61-63` and `docs/release.md:11`; add `CHANGELOG.md`, `CONTRIBUTING.md`, PR template (§11.4); write the third-party dependency policy (Q3) and `THIRD_PARTY.md`; run an authorised secret scan over history (e.g. gitleaks) and record the result; define the tagging scheme.
- **Excluded:** publishing a release; changing dependencies.
- **Dependencies:** none technically; owner decisions Q3, Q5.
- **Sequence:** decisions → files → scan → docs.
- **Verification / acceptance:** `LICENSE` present and referenced by README and package; secret scan report attached with zero unresolved findings; policy document states how each future dependency is acquired, pinned, and attributed.
- **Completion:** REL-001 and DOC-001 licensing criteria met.
- **Delivery:** branch `feat/production-readiness-p02-licensing`, published, one PR.
- **Risk/effort:** Small. Risk: scan finds a secret in history — rotate the credential first; history rewriting requires separate explicit owner approval.
- **Status (2026-11-15):** **COMPLETE** and merged through [PR #3](https://github.com/NovrusShehaj/2D-3D-GameEngine/pull/3). Decisions: Q5 MIT, copyright (c) 2026 Novrus Shehaj; Q3 hybrid policy; secret scan authorized and clean. The PR's CI jobs never started because of the external billing blocker (B2); P02 acceptance is based on the retained local evidence. Local evidence: [`.agents/evidence/p02/`](evidence/p02/README.md).

#### P02 execution record

| Scope item | Result |
| --- | --- |
| Q5 licence | MIT selected and recorded in `LICENSE`, README, release notes, and the package. Copyright line: `Copyright (c) 2026 Novrus Shehaj`. |
| Q3 dependency policy | Hybrid policy adopted: system packages for platform dependencies; vendored small libraries with provenance; `FetchContent` pinned to a full commit hash for larger libraries; no floating versions. |
| Licence and attribution | `LICENSE`, `THIRD_PARTY.md`, and the existing `docs/dependency-notices/` are linked from the README and release notes. |
| Release hygiene | `CHANGELOG.md`, `CONTRIBUTING.md`, and `.github/PULL_REQUEST_TEMPLATE.md` added. |
| Versioning | Semantic-versioning and annotated `vMAJOR.MINOR.PATCH` tagging scheme defined in `docs/release.md`; first tag deliberately not created. |
| Secret scan | gitleaks 8.30.1 over all commits reachable from all refs (`--all`, redacted); full history, ~4.65 MB, **0 findings**. Report and log in `.agents/evidence/p02/`; method in `docs/security-scan.md`. |
| Package | CMake installs `LICENSE`, `THIRD_PARTY.md`, and `CHANGELOG.md` under `share/doc/GameEngine`; package compatibility uses `SameMinorVersion` while in `0.x`. |
| Source archive | `scripts/source_archive.py` includes `LICENSE`, `CHANGELOG.md`, `CONTRIBUTING.md`, `THIRD_PARTY.md`, and `docs/security-scan.md`; extracted archive configures/builds/tests. |
| Verification | Debug, Release, and ASan+UBSan builds/tests pass; relocated consumer exits 0; installed docs present; source archive builds/tests; format gate exits 0. No release or tag was created. |

| Acceptance check | Result | Evidence |
| --- | --- | --- |
| `LICENSE` present and referenced by README and package | pass | `LICENSE`, `README.md`, `share/doc/GameEngine/LICENSE` |
| Secret scan attached with zero unresolved findings | pass, 0 findings | `docs/security-scan.md`, `.agents/evidence/p02/gitleaks-report.json` |
| Policy states acquisition, pinning, and attribution | pass | `THIRD_PARTY.md` |
| Changelog, contribution guide, PR template, tagging scheme | pass | `CHANGELOG.md`, `CONTRIBUTING.md`, `.github/PULL_REQUEST_TEMPLATE.md`, `docs/release.md` |
| Release excluded | confirmed; no tag or publication | repository state |

### Phase 03 — Core diagnostics, memory configuration, and API seam cleanup

- **Objective:** give the engine an error-reporting spine before subsystems that fail in interesting ways arrive. **Priority:** P1. **Class:** production-critical.
- **Current state:** D6, D7, D10.
- **Scope:** `Core/Log` (levels, pluggable sink, default stderr sink); `ENGINE_ASSERT`/`ENGINE_VERIFY` with a defined Release behaviour; fatal-error handler that logs and, where the platform provides it, prints a stack trace; route existing `std::cerr`/`fprintf` through the logger; memory sizes in `Config`; per-frame scratch arena reset by the run loop (or removal of the global service if the owner prefers); move `InitForTesting`, `s_ActiveInputSystem`, and backing-failure counters behind a private header compiled for tests only; benchmark stops including `../src/...`.
- **Excluded:** third-party logging library; structured/remote logging; crash-dump upload.
- **Dependencies:** P01.
- **Sequence:** logger → assert → reroute output → memory config → seam relocation → docs.
- **Verification:** unit tests capture sink output for each level and for assertion failure; frame-arena reset and exhaustion tests; a CMake check that installed headers contain none of the test symbols; all existing tests still pass.
- **Acceptance:** no direct `std::cerr`/`fprintf` in `src/Engine` outside the default sink; `grep -r "ForTesting\|backingFailureCountdown" <install-prefix>/include` is empty; sanitizer job green.
- **Completion:** D6, D7, D10 closed.
- **Delivery:** branch `feat/production-readiness-p03-core-diagnostics`, published, one PR.
- **Risk/effort:** Small–Medium. Risk: logging from GLFW callbacks must not throw — keep the existing containment pattern.
- **Status (2026-11-15):** **COMPLETE** on `feat/production-readiness-p03-core-diagnostics`; [PR #4](https://github.com/NovrusShehaj/2D-3D-GameEngine/pull/4) is merged. D6, D7, and D10 are closed. GitHub Actions were deferred for this phase by explicit owner instruction; the local ASan+UBSan matrix is the evidence under the documented alternative. P01 remains the CI-activation phase. Local evidence: [`.agents/evidence/p03/`](evidence/p03/README.md).

#### P03 execution record

| Scope item | Result |
| --- | --- |
| `Core/Log` | `include/Engine/Core/Log.hpp` and `src/Engine/Core/Log.cpp`: Trace/Debug/Info/Warning/Error/Fatal, inclusive level filtering, pluggable sink, default stderr sink, and a fatal path with a POSIX stack trace where `execinfo.h` exists. |
| Assertions | `ENGINE_ASSERT` compiles out under `NDEBUG` and does not evaluate its condition; `ENGINE_VERIFY` always evaluates and fatals. The fatal message includes file/line and aborts. |
| Output routing | Application GLFW callbacks/diagnostics and Memory errors route through `Log`; `Log.cpp` is the only engine runtime source that writes directly to stderr. |
| Memory configuration | `MemoryConfig` (`linearSize`, `poolSlotSize`, `poolSlotAlignment`, `poolSize`) is stored in `Application::Config::memory`; `Memory::Init(config)` is transactional and rejects invalid sizes without partial state. |
| Frame arena | The run loop clears the linear allocator at the start of every frame, including before the first `Update`; `Memory::ResetFrameArena()` preserves peak usage. Tests cover reset and exhaustion. |
| Test seams | `src/Engine/Testing/TestSeams.hpp`/`.cpp` compile only into EngineTests with `ENGINE_TESTING`; `InitForTesting` and `s_ActiveInputSystem` are removed from public headers; backing failures use a test-only hook; the benchmark uses `Memory::GetLiveBackingCount()`. |
| Installed-header policy | `cmake/CheckInstalledHeaders.cmake` rejects `InitForTesting`, `s_ActiveInputSystem`, and `backingFailureCountdown` in an installed include tree; 10 public headers pass. |
| Tests | 68 deterministic cases plus the separate `engine-assertion-failure` wrapper; new logging, memory-config, frame-arena, and assertion tests. |
| Verification | Debug, Release, and ASan+UBSan with GCC plus Debug and Sanitize with Clang; installed-header check; relocated consumer; source-archive build/test; benchmark; format gate. |

| Acceptance check | Result | Evidence |
| --- | --- | --- |
| No direct `std::cerr`/`fprintf` in engine runtime sources outside the default sink | pass (tests excluded) | `.agents/evidence/p03/no-direct-stderr.log` |
| `ForTesting`/`backingFailureCountdown`/`s_ActiveInputSystem` absent from installed headers | pass | `.agents/evidence/p03/installed-header-check.log` |
| Sanitizer configuration green | **local pass**; hosted job deferred by owner for this phase (P01) | `.agents/evidence/p03/Sanitize-ctest.log`, `clang-Sanitize-ctest.log` |
| All existing tests still pass | 68/68 in five configurations | `.agents/evidence/p03/*-test-cases.log` |
| D6, D7, D10 closed | pass | §3.6 closure and this record |

The hosted sanitizer criterion was **deferred by explicit owner instruction on 2026-11-15**, not passed. Phase 03 is complete under the roadmap's documented-alternative clause: the local ASan+UBSan matrix is the accepted evidence, the GitHub Actions jobs never start because of the repository billing blocker (B2), and P01 remains the owner of hosted CI activation. This waiver does not satisfy release gate §4.5 condition 2; a release still requires a green hosted CI run.

### Phase 04 — Fixed-timestep loop and frame pacing

- **Objective:** deterministic-rate simulation hook and a loop that does not waste CPU. **Priority:** P1. **Class:** production-critical (prerequisite for all physics).
- **Current state:** variable step only (D11); idle busy-spin (D3).
- **Scope:** accumulator in `FrameLoop` driving a new `virtual void FixedUpdate(float fixedDt)`; configurable fixed rate (default 60 Hz) and maximum catch-up steps per frame; `Render` receives or can query an interpolation alpha; `glfwWaitEventsTimeout` while minimized or paused; optional frame limiter when vsync is off.
- **Excluded:** physics; multithreaded simulation; rollback/replay determinism.
- **Dependencies:** P03.
- **Sequence:** fake-platform tests for the new timing rules first → accumulator → alpha → wait path → limiter → docs.
- **Verification:** injected-clock tests: elapsed time T yields ⌊T·rate⌋ fixed steps; stall of 10 s yields at most the capped number of steps; alpha in [0,1); minimized state calls the wait function (fake counter) and never spins; existing 8 application tests unchanged.
- **Acceptance:** tests above pass in all CI configurations; no existing hook contract changes.
- **Completion:** D3, D11 closed; TIME-001 complete.
- **Delivery:** branch `feat/production-readiness-p04-frame-loop`, published, one PR.
- **Risk/effort:** Small. Risk: changing loop order breaks input edge timing — the 19 input tests guard this.
- **Status (2026-11-15):** **COMPLETE** and merged through [PR #5](https://github.com/NovrusShehaj/2D-3D-GameEngine/pull/5). D3, D11, and TIME-001 are closed. GitHub Actions remain deferred by the owner's CI waiver; the local GCC/Clang and ASan+UBSan matrices pass. Local evidence: [`.agents/evidence/p04/`](evidence/p04/README.md).

#### P04 execution record

| Scope item | Result |
| --- | --- |
| Fixed accumulator | `FrameLoop` keeps a persistent accumulator and runs `FixedUpdate(fixedDt)` at `Config::fixedUpdateRate` (default 60 Hz) with `Config::maxCatchUpSteps` (default 8). Excess time is dropped at the cap. |
| Interpolation alpha | `GetInterpolationAlpha()` exposes the accumulator remainder divided by the fixed step in `[0, 1)`; `Render`'s signature is unchanged. |
| Hook order | Input finalization still precedes simulation; `FixedUpdate` runs before the variable-step `Update`. All fixed steps in a frame see the same input snapshot. `Close()` in `FixedUpdate` stops before `Update`/`Render`. |
| Idle pacing | Minimized and unfocused-paused frames call `glfwWaitEventsTimeout(0.1)` and reset the clock baseline; they do not spin. |
| Frame limiter | Optional `Config::frameLimiter`/`frameLimitRate` paces active frames when `vsync=false`; ignored when vsync is on. |
| Validation | Non-finite/non-positive fixed or limiter rates and zero catch-up steps are rejected at construction. |
| Tests | Six new application tests: elapsed-time accumulator/alpha, stall cap, paused wait, minimized wait, invalid timing config, and the limiter path. Existing application/input tests are unchanged. |
| Verification | 74/74 cases in GCC Debug/Release/Sanitize and Clang Debug/Sanitize; assertion-death and real-GLFW lifecycle tests pass; installed-header, consumer, source-archive, benchmark, format, and lint checks pass. |

| Acceptance check | Result | Evidence |
| --- | --- | --- |
| Elapsed T yields ⌊T·rate⌋ fixed steps | pass (50 Hz, 5 × 10 ms → 2 steps) | `application.fixed_update_accumulator_and_alpha` |
| 10 s stall yields at most the catch-up cap | pass (60 Hz, cap 3 → 3 steps) | `application.fixed_update_stall_is_capped` |
| Alpha in `[0, 1)` | pass | `application.fixed_update_accumulator_and_alpha` |
| Minimized state waits and never spins | pass | `application.minimized_waits_and_does_not_spin` |
| Paused state waits and never spins | pass | `application.pause_waits_and_does_not_spin` |
| Existing app/input tests unchanged | pass | full `engine-tests` run |
| All configurations | **local pass** (GCC/Clang, Debug/Release/Sanitize); hosted CI deferred by owner | `.agents/evidence/p04/` |
| No existing hook contract changes | pass; `FixedUpdate` is additive and `Update`/`Render` signatures are unchanged | `Application.hpp` |

The hosted CI criterion is not claimed green. The owner's CI deferral applies to this phase; release gate §4.5 condition 2 remains open until a hosted matrix runs.

### Phase 05 — Platform abstraction and portability

- **Objective:** compile and pass headless tests on Linux, Windows, and macOS; remove GLFW/GL from the public API. **Priority:** P1. **Class:** production-critical for outside use.
- **Current state:** D8, D9; presets pin generator and compiler; CI Linux only.
- **Scope:** `Platform/Window` extracted from `Application`; engine `Key`/`MouseButton`/`GamepadButton`/`GamepadAxis` enums; window events (resize, focus, close, DPI) delivered through a small event queue; vendored GL 3.3 core loader (glad) initialised after context creation; forward-compat and debug-context hints; `KHR_debug` callback routed to the logger when available; generator-neutral presets; dependency acquisition per the P02 policy; Windows (MSVC) and macOS (AppleClang) CI jobs running the `unit` label.
- **Excluded:** second graphics backend; multi-window; mobile/console; IME composition.
- **Dependencies:** P02 (policy), P04.
- **Sequence:** window extraction (no behaviour change) → enums with compatibility overloads → events → loader → hints/debug → presets → Windows job → macOS job.
- **Verification:** public headers compile with no GLFW include path; all existing tests pass on three OSes; Xvfb smoke still passes; manual checklist executed once per OS (resize, minimize/restore, fullscreen, high-DPI, focus loss, controller hotplug) and recorded.
- **Acceptance:** three-OS CI green; `grep -r "GLFW" include/` empty; manual checklist results committed; PLAT-001 acceptance criteria met in full.
- **Completion:** PLAT-001, API-001, BUILD-001 complete; D8, D9 closed; contradiction C1 resolved.
- **Delivery:** branch `feat/production-readiness-p05-platform`, published. If the diff exceeds the §11.6 size guideline, split into `p05a-window`, `p05b-loader`, `p05c-ci-matrix` sub-branches, each with its own PR.
- **Risk/effort:** Medium–Large. Risks: breaking API change (mitigate with one-version deprecated overloads); MSVC warnings; macOS runner cost.
- **Status (2026-11-15):** **PARTIALLY COMPLETE**, merged through [PR #6](https://github.com/NovrusShehaj/2D-3D-GameEngine/pull/6) as `234fcb3`. The platform API, loader, events, presets, and Windows/macOS job definitions are implemented and Linux-verified. Three-OS CI and the per-OS manual checklist have not executed, so PLAT-001, API-001, BUILD-001, and C1 remain open. D8/D9 code fixes are in place but verification-pending. Local evidence: [`.agents/evidence/p05/`](evidence/p05/README.md).

#### P05 execution record

| Scope item | Result |
| --- | --- |
| `Platform/Window` | Public `Window` owns native window, GL context, event queue, content scale, poll/wait/swap, and close state. GLFW/GL stay in `src/Engine/Platform/Window.cpp` and implementation files. |
| Input enums and values | `Key`, `MouseButton`, `GamepadButton`, `GamepadAxis`, `KeyAction`, `CursorMode`; `SetKeyState`/`SetButtonState` and all query methods accept them; `Mouse` returns engine `Vec2`. Integer overloads remain for one `0.x` release. |
| Events | Resize, framebuffer-resize, focus gained/lost, close requested, and content-scale events are queued by `Window`, drained by `Application`, and delivered through `OnWindowEvent()`; focus loss resets input synchronously. |
| GL loader | Vendored glad 2.0.8 for GL 3.3 core + `GL_KHR_debug`; loaded after context creation; forward-compatible and diagnostic/debug context hints; debug messages routed to `Core/Log`. |
| Presets / dependency policy | Base presets are generator/compiler-neutral; Windows and macOS jobs added (macOS uses the supported `macos-15` label); GLM removed after `Vec2` migration. glad is vendored under `third_party/glad/` with its notice. |
| Headers | 13 public headers compile with only `-Iinclude` (no platform/graphics include path); installed headers contain no platform types. |
| Linux verification | 74/74 cases in GCC Debug/Release/Sanitize and Clang Debug/Sanitize; graphics lifecycle and real-display smoke pass; consumer/source archive/benchmark/format checks pass. |

| Acceptance check | Result | Evidence |
| --- | --- | --- |
| Public headers compile with no platform include path | pass (13 headers) | `.agents/evidence/p05/public-header-check.log` |
| `grep -r "GLFW" include/` empty | pass | `.agents/evidence/p05/public-api-grep.log` |
| All existing tests pass on Linux | pass | `.agents/evidence/p05/*-test-cases.log` |
| Xvfb smoke | not run locally (Xvfb unavailable); CI `graphics` job defined; real-display 120-frame smoke passes with vsync disabled | `.agents/evidence/p05/sandbox-120-frames.log` |
| Windows/macOS CI green | **not met** — jobs defined, never executed | `.agents/evidence/p05/ci-status.log` |
| Manual resize/minimize/fullscreen/high-DPI/focus/controller checklist per OS | **not met** — not executed | `.agents/evidence/p05/manual-checklist.md` |
| PLAT-001 / API-001 / BUILD-001 complete | **not met** — partial until cross-platform and manual verification | this record |

Phase 05 is therefore **not 100% complete**. The implementation is merged only under the same owner-approved deferral used for P01/P03/P04, with the cross-platform acceptance left explicitly open. The T0 `0.2.0` tag remains blocked by these checks and by §4.5 condition 2.

**Milestone T0 — Foundation release `0.2.0`** may be tagged after P00–P05 if §4.5 conditions hold. It must be described as a foundation, not a game engine.

---

### Phase 06 — Render core (OpenGL 3.3 device layer)

- **Objective:** the first real drawing, with resource lifecycle and error reporting. **Priority:** P1. **Class:** feature-enabling.
- **Current state:** `glViewport` and `glClear` only.
- **Scope:** `RenderDevice` with RAII `Shader` (compile/link logs surfaced through the logger with source line context), `VertexBuffer`/`IndexBuffer`/`VertexLayout`, `Texture2D`, `Framebuffer`, blend/depth/scissor state, clear, draw; GPU objects released on the main thread before context destruction; draw-call and state-change counters; headless image tests under Mesa llvmpipe (render to framebuffer, read back, compare with tolerance).
- **Excluded:** sprites, meshes, materials, multi-backend abstraction, compute, instancing.
- **Dependencies:** P05.
- **Sequence:** shader + error reporting → buffers/layout → triangle test → textures → framebuffers → state → counters → teardown-order tests.
- **Verification:** image tests for a coloured triangle and a textured quad; negative tests (shader syntax error returns a failed object and a logged message, no crash); leak check: zero live GL objects at shutdown (device-side counters); sanitizer job green.
- **Acceptance:** all image tests within tolerance on the CI software renderer; resource counters zero at exit; Sandbox draws a textured quad.
- **Delivery:** branch `feat/production-readiness-p06-render-core`, published, one PR with a screenshot.
- **Risk/effort:** Medium. Risk: software-renderer pixel differences — tolerance thresholds, never exact equality.
- **Status (2026-11-16):** **PARTIALLY COMPLETE** — implementation is merged through [PR #7](https://github.com/NovrusShehaj/2D-3D-GameEngine/pull/7) as `9b5715d` and passes locally on Mesa llvmpipe, but its explicit CI software-renderer acceptance has not run. Hosted CI remains blocked by billing (B2); Windows/macOS execution is also pending.

#### P06 execution record

| Scope item | Result |
| --- | --- |
| Render device | `RenderDevice` owns one main-thread GL 3.3 context binding, a dynamic vertex array, viewport/clear, blend/depth/scissor state, texture binding, uniforms, and indexed/non-indexed draw submission. |
| RAII resources | `Shader`, `VertexBuffer`, `IndexBuffer`, `Texture2D`, and `Framebuffer` are move-only and release GL objects in their destructors. They must be destroyed before the device/window. |
| Shader diagnostics | Compile/link failures return an invalid object, expose `GetError()`, log the compiler/linker message, and print source lines around the reported GLSL line. |
| Counters | Draw-call, state-change, GL-error, and live-resource counters; the static live count covers programs, buffers, textures, framebuffers, renderbuffers, and vertex arrays. |
| Image tests | `RenderTests` renders a coloured triangle and a procedural textured quad into a 64×64 RGBA8 framebuffer, reads pixels back, and compares channel values within tolerance. |
| Negative/leak tests | A bad shader must fail with a logged line context; all resources must be gone after teardown; the process exits nonzero on any failure. |
| Sandbox | Draws a full-screen textured quad and can write a PPM screenshot (`--screenshot`). |
| Software renderer | Local runs use Mesa llvmpipe (`LIBGL_ALWAYS_SOFTWARE=1`); hardware Mesa also passes. CI defines the same llvmpipe/Xvfb path. |

| Acceptance check | Result | Evidence |
| --- | --- | --- |
| Coloured-triangle image test within tolerance | pass on llvmpipe (and hardware Mesa) | `.agents/evidence/p06/` |
| Textured-quad image test within tolerance | pass on llvmpipe (and hardware Mesa) | `.agents/evidence/p06/` |
| Shader syntax error returns failed object + logged message | pass | `.agents/evidence/p06/` |
| Zero live GL resources at shutdown | pass | `.agents/evidence/p06/` |
| Sanitizer job green | local ASan+UBSan passes | `.agents/evidence/p06/` |
| Sandbox draws textured quad | pass; screenshot captured | `.agents/evidence/p06/sandbox.png` |
| CI software renderer green | **not met** — hosted CI never starts (B2) | `.agents/evidence/p06/ci-status.log` |

### Phase 07 — Asset system foundation

- **Objective:** reliable loading, caching, and lifetime for files the engine needs. **Priority:** P1. **Class:** feature-enabling.
- **Current state:** absent.
- **Scope:** asset root resolution (development directory and packaged location); typed generational handles; cache with reference counting and explicit unload; loaders for PNG/JPEG (stb_image), text/shader sources, and JSON (a small vendored parser); placeholder assets on failure with logged cause; path sanitisation (no escape from the asset root).
- **Excluded:** async loading (P20), hot reload (P19), cooking/compression, model import (P14).
- **Dependencies:** P03, P06 (textures).
- **Sequence:** root/path → handles → cache → image loader → text/JSON → failure policy → tests.
- **Verification:** unit tests for handle reuse/staleness, double release, missing file, corrupt image (fuzz-style truncated inputs under ASan), path traversal rejection; integration test loads a texture and renders it.
- **Acceptance:** no crash or sanitizer finding on any malformed input in the test corpus; cache reports zero live assets at shutdown.
- **Delivery:** branch `feat/production-readiness-p07-assets`, published, one PR.
- **Risk/effort:** Medium. Risk: file parsing is the engine's first untrusted-input surface — fuzz corpus is mandatory, not optional.
- **Status (2026-11-16):** **COMPLETE (local implementation)** — merged through [PR #8](https://github.com/NovrusShehaj/2D-3D-GameEngine/pull/8) as `a96c1f6`; local unit, sanitizer, path/fuzz, JSON, and PNG/JPEG render tests pass. Hosted fuzz/image execution and Windows/macOS verification remain unexecuted under the project-wide CI blocker (B2).

#### P07 execution record

| Scope item | Result |
| --- | --- |
| Asset root | `ENGINE_ASSET_ROOT`, working-directory `assets/`, executable-adjacent `assets/`, and packaged `share/GameEngine/assets`; explicit root supported for tests. |
| Path sanitisation | Rejects empty/absolute paths, `..` components, and canonical targets outside the root, including symlink escapes. |
| Handles/cache | Typed `AssetHandle<T>` with index+generation; cache deduplicates by type+canonical path; `Release` decrements and destroys at zero; `Unload` destroys immediately and stales every handle. |
| Loaders | stb_image PNG/JPEG to RGBA8, text/shader source files, and picojson JSON flattened to dotted scalar paths. Placeholder assets retain the logged cause. |
| Lifetime | `Shutdown`/destructor release every cached asset; count returns to zero. Texture assets must die before the render device/window. |
| Unit tests | Handle reuse/staleness, double release, unload with multiple references, missing files, path traversal/symlink escape, valid/invalid JSON, and shutdown. |
| Fuzz/image path | The graphics test loads a PNG and JPEG, renders the PNG, and feeds truncated/random image inputs through the real decoder under ASan/UBSan. |
| Vendoring | stb_image pinned to `9600522de53973336fa033a289858a4354cbb04c`; picojson v1.3.0 pinned to `25fc213cca61ea22b3c2e4db8def9927562ba5f7`; licences and READMEs are installed/source-archived. |

| Acceptance check | Result | Evidence |
| --- | --- | --- |
| Malformed inputs cause no crash or sanitizer finding | pass locally (truncated PNGs, random bytes, invalid JSON) | `.agents/evidence/p07/` |
| Cache reports zero live assets at shutdown | pass | `.agents/evidence/p07/` |
| Path traversal rejected | pass, including symlink escape | `.agents/evidence/p07/` |
| PNG/JPEG load and texture render | pass on llvmpipe and hardware Mesa | `.agents/evidence/p07/` |
| Hosted fuzz/image CI green | **not met** — hosted CI never starts (B2) | `.agents/evidence/p07/ci-status.log` |
| Windows/macOS asset execution | **not met** — no runner execution | `.agents/evidence/p07/ci-status.log` |

### Phase 08 — 2D rendering

- **Objective:** everything needed to draw a platformer. **Priority:** P1. **Class:** feature-enabling.
- **Scope:** `SpriteBatch` (texture-sorted batching, atlases, tint, flip, rotation, blend modes, sorting layers); `Camera2D` with virtual resolution and integer/pixel-perfect scaling; tilemap renderer with chunked static batches; text rendering (stb_truetype-baked atlas or bitmap fonts); debug draw (lines, rectangles, text); Tiled JSON map import (tile layers, object layers).
- **Excluded:** lighting, particles (P12), custom editor, signed-distance-field text.
- **Dependencies:** P06, P07.
- **Sequence:** batcher → camera → atlas → tilemap → text → debug draw → Tiled import. Likely split into `p08a-sprites`, `p08b-tilemap-text`.
- **Verification:** image tests per feature; batching test asserts draw-call count for N sprites sharing an atlas; stress scene of 10,000 sprites recorded on the CI runner as a baseline (not a gate until a reference machine exists — Q9).
- **Acceptance:** image tests pass; a Tiled sample map renders identically (within tolerance) to a committed reference image; resize keeps aspect per the documented policy.
- **Delivery:** branch `feat/production-readiness-p08-render2d` (or the two sub-branches), published, PR(s) with screenshots.
- **Risk/effort:** Large. Risk: PR size — split as above.
- **Status (2026-11-16):** **COMPLETE (local implementation)** — merged through [PR #9](https://github.com/NovrusShehaj/2D-3D-GameEngine/pull/9) as `70ab912`; local image/reference/stress tests pass. Hosted CI and Windows/macOS execution remain blocked by billing (B2), and the 10k-sprite timing is a local baseline, not a gate.

#### P08 execution record

| Scope item | Result |
| --- | --- |
| Sprite batch | Layer/texture/blend grouping, tint, flip, rotation, origin, alpha/additive blend, `TextureAtlas`, and draw-call counters. |
| Camera | `Camera2D` virtual resolution, zoom, integer scaling with letterboxing, fractional aspect-fit fallback, and screen/world transforms. |
| Tilemap | Row-major `Tilemap` plus chunked static `TilemapRenderer`; one draw per non-empty chunk. |
| Text | Built-in public-domain font8x8 table baked into a nearest-filtered bitmap atlas; ASCII text with tint/scale. |
| Debug draw | Lines, filled/outlined rectangles, and text through `SpriteBatch`/`TextRenderer`. |
| Tiled import | Orthogonal JSON maps with embedded tilesets, array tile data, tile layers, and object layers; external TSX/compressed data fail clearly. |
| Image tests | Sprite batch/sorting/tint/flip, camera, text/debug, tilemap, and committed `tests/assets/sample-map-reference.png` comparisons. |
| Stress | 10,000 same-texture sprites -> one draw call; local `stress_10000_ms` baseline (~8 ms on llvmpipe). |

| Acceptance check | Result | Evidence |
| --- | --- | --- |
| Image tests pass | pass on Mesa llvmpipe | `.agents/evidence/p08/` |
| Tiled sample map matches committed reference within tolerance | pass | `.agents/evidence/p08/` |
| Resize keeps aspect per documented policy | pass (1280×720 and 1000×700 around 320×180) | `Render2DTests` |
| Batching draw-call count | pass: 4 sprites -> 1; 10,000 sprites -> 1 | `Render2DTests` |
| Hosted CI software renderer | **not met** — Actions never start (B2) | `.agents/evidence/p08/ci-status.log` |
| Windows/macOS execution | **not met** — no runner execution | `.agents/evidence/p08/ci-status.log` |

### Phase 09 — Scene, entities, and serialization

- **Objective:** a data model for game objects that can be saved, loaded, and switched. **Priority:** P1. **Class:** feature-enabling.
- **Scope:** ADR choosing in-house sparse-set store vs. EnTT (§5.5); entity handles; core components (Transform2D, Sprite, TilemapRef, Camera, Tag); system update order tied to `FixedUpdate`/`Update`; scene manager with load/unload/transition; versioned JSON scene format with round-trip guarantee; gameplay event bus.
- **Excluded:** 3D components (P14+), prefab inheritance, editor, networking replication.
- **Dependencies:** P07, P08.
- **Verification:** unit tests for create/destroy/handle staleness and iteration during destruction; round-trip test (load → save → byte-compare after normalisation); loading a file with an unknown newer version fails with a clear error; previous-version fixture kept in the repository once a second version exists.
- **Acceptance:** round-trip and version tests pass; scene transition leaks nothing (asset and entity counters return to baseline).
- **Delivery:** branch `feat/production-readiness-p09-scene`, published, one PR including the ADR.
- **Risk/effort:** Medium–Large. Risk: over-engineering the entity model — the ADR must cite Gate A needs, not Gate C.
- **Status (2026-11-16):** **COMPLETE (local implementation)** — merged through [PR #10](https://github.com/NovrusShehaj/2D-3D-GameEngine/pull/10) as `451aa73`; local scene tests pass. Hosted CI and Windows/macOS execution remain blocked by billing (B2).

#### P09 execution record

| Scope item | Result |
| --- | --- |
| ADR | [ADR 0001](../docs/adr/0001-entity-model.md) selects the in-house sparse-set store for Gate A scale and rejects EnTT for now. |
| Entity handles | 1-based `Entity { index, generation }`; destroy increments generation and recycles the index; stale handles fail lookup and cannot receive components. |
| Components | Dense sparse-set pools for `Transform2D`, `Sprite`, `TilemapRef`, `Camera`, and `Tag`. |
| Systems/events | Ordered `FixedUpdate`/`Update` system lists and a typed `EventBus` that copies handlers before dispatch. |
| Serialization | Canonical fixed-order JSON, `format: GameEngine.Scene`, `version: 1`, fixed component fields, and committed `scene-v1.json` fixture. |
| Scene manager | Transactional load/transition, unload, entity-count baseline, and asset-cache release; failed transitions retain the old scene. |
| Tests | Handle staleness/reuse, iteration during destruction, systems/events, JSON round-trip/byte-normalisation, newer-version rejection, and transition counters. |

| Acceptance check | Result | Evidence |
| --- | --- | --- |
| Round-trip and version tests pass | pass | `.agents/evidence/p09/` |
| Scene transition leaks nothing | pass: entity count and asset live count return to baseline | `.agents/evidence/p09/` |
| Previous-version fixture | `tests/assets/scene-v1.json` committed; no second format version exists yet | repository fixture |
| Hosted CI / Windows / macOS | **not met** — Actions never start (B2); no runner execution | `.agents/evidence/p09/ci-status.log` |

### Phase 10 — 2D collision, queries, and character controller

- **Objective:** stable, responsive platformer movement. **Priority:** P1. **Class:** feature-enabling.
- **Scope:** fixed-step 2D collision world: AABB and tile-grid colliders, layers/masks, triggers with enter/exit events, swept movement (no tunnelling at the documented maximum speed), ray/box/overlap queries, spatial hash broadphase; kinematic character controller in `Gameplay/`: grounding, slopes (if decided), one-way platforms, moving platforms, coyote time, jump buffering, variable jump height; debug draw of colliders. ADR on Box2D for rigid bodies (integrate now, later, or never).
- **Excluded:** joints, ragdolls, soft bodies, 3D.
- **Dependencies:** P04, P09.
- **Verification:** deterministic unit tests (same inputs → same positions, bit-identical on one platform); regression scenes: resting on ground for 10,000 steps without jitter or sinking, corner cases at tile seams, fast-mover against thin wall, one-way platform from below/above, moving-platform carry; performance sample of 1,000 dynamic boxes on the CI runner recorded as a baseline.
- **Acceptance:** all regression scenes pass at 30, 60, 144, and uncapped render rates with identical simulation results (fixed step); no tunnelling in the documented speed range.
- **Delivery (owner override):** combined branch `feat/production-readiness-p10-p11-physics-audio`, published with [PR #11](https://github.com/NovrusShehaj/2D-3D-GameEngine/pull/11); short recording in `evidence/p10-p11/physics-audio-demo.mp4`. The original separate P10 branch is superseded for this execution.
- **Risk/effort:** Large. Risk: "feel" is subjective — expose tunables and ship a tuned default exercised by the P13 slice.


**Execution record (2026-11-16): implementation/local automated verification complete;
overall PARTIALLY COMPLETE.**

- [x] `Physics2D::World`: swept AABB movement, tile-grid expansion, spatial hash,
  stable IDs, symmetric layers/masks, buffered trigger enter/exit, ray/box/overlap
  queries and collider debug drawing.
- [x] `Gameplay::CharacterController`: grounding, one-way/drop-through surfaces,
  horizontal/vertical moving-platform carry, coyote time, jump buffer, variable
  height and exposed tuned defaults; zero-grace direct jumps also tested.
- [x] ADR 0002: defer slopes and Box2D rigid bodies. Movement is kinematic;
  multi-rider pushing/crushing needs a future gameplay policy. See
  `docs/adr/0002-physics2d.md` and `docs/physics-audio.md` for platform ordering.
- [x] Regressions: 10,000 resting steps; seams, corners, 0.01-unit thin wall at
  10,000 units/tick; one-way from below/above; moving-platform carry. Required
  regression traces are byte-identical at 30/60/144/1,000 FPS schedules (the last
  represents high uncapped rendering), 10,000 simulation ticks each.
- [x] Real `PhysicsAudio2D` loop/input/render/physics/audio sample and recording.
  Sample exposed/fixed Application's raw viewport reset bypassing renderer state.
- [x] Five local Release baselines for 1,000 caller-driven boxes / 600 ticks;
  CI Release workflow now records its own baseline. No impulse/stacking claim.
- [x] GCC Debug/Release/ASan+UBSan and Clang Debug/ASan+UBSan: 7/7 full CTest
  registrations; public header/package/source archive/format/workflow checks pass.
- [ ] Hosted CI-runner baseline and supported-OS execution (B2/Q2).
- [ ] Review/cooling period and merge. Published PR is not phase completion.

Evidence: [P10–P11](evidence/p10-p11/README.md). Supported sweep bounds, float
precision, initial-overlap rejection and 600,000 units/s at 60 Hz maximum are
specified in `docs/physics-audio.md`; no tunnelling observed in the tested range.

### Phase 11 — Audio

- **Objective:** sound effects and music. **Priority:** P1. **Class:** feature-enabling. **Parallelizable** with P08–P10.
- **Scope:** miniaudio integration behind `Audio/`; load WAV/OGG/MP3 via the asset system; one-shot and looping playback, streaming music, buses (master/music/SFX) with volume, pause/resume on focus loss per policy; callbacks contained like GLFW callbacks; null device for CI.
- **Excluded:** 3D spatialisation (P16), DSP effects, middleware integration.
- **Dependencies:** P07.
- **Verification:** null-device tests for lifecycle and mixing state; decode tests against small fixtures; malformed-file corpus under ASan; manual audible check recorded per OS.
- **Acceptance:** no audio thread sanitizer findings (add a TSan job for the audio tests); clean shutdown with playing sounds.
- **Delivery (owner override):** same combined branch and [PR #11](https://github.com/NovrusShehaj/2D-3D-GameEngine/pull/11) as P10. The original separate P11 branch is superseded for this execution.
- **Risk/effort:** Medium. Risk: first multithreaded code in the engine — confine shared state to the library's documented thread-safe API.


**Execution record (2026-11-16): implementation/local automated verification complete;
overall PARTIALLY COMPLETE.**

- [x] Pinned miniaudio behind `Audio/`, with WAV/OGG/MP3 typed asset loaders,
  one-shot/loop voices, incremental compressed-memory music, master/music/SFX
  volumes, focus pause/resume policy, library-contained callbacks and null mixer.
- [x] ADR 0003 documents main-thread control/library mixer boundaries, retained
  source ownership, cached-block latency and 64 MiB compressed-source limit.
  Disk-backed streaming above that bound remains an extension.
- [x] Null lifecycle/mixing/decode tests; malformed random/truncated corpus under
  ASan/UBSan; asset-unload survival; shutdown with active voices and zero counts.
- [x] TSan passes with instrumented mixer/decoders and concurrent creation,
  pause/resume and destruction of voices during mixing. An upstream stb_vorbis
  CRC global-table race was found and fixed with immutable equivalent data;
  patch, checksums and licence review are recorded. No TSan suppression.
- [x] Dedicated CI `audio-tsan` job added; sample demonstrates focus forwarding
  and jump sounds. Full X11 sanitizer matrices pass with leak detection enabled.
- [ ] Recorded audible checks on Linux, Windows and macOS; null mixing does not
  certify physical audio. Checklist: `docs/physics-audio.md`.
- [ ] Execute hosted audio TSan/OS jobs (B2/Q2), complete review and merge.
- [ ] Follow up native Wayland libdecor/GTK leak findings retained in evidence;
  they are outside the changed audio/physics code and are not suppressed.

Evidence and remaining gates: [P10–P11](evidence/p10-p11/README.md).

### Phase 12 — 2D gameplay framework and UI

- **Objective:** the reusable layer between engine systems and a game. **Priority:** P1. **Class:** feature-enabling.
- **Scope:** input action maps (keyboard/mouse/gamepad bindings, dead zones, rebinding, serialisation); sprite animation clips and state machine; game-state stack (menu/play/pause); save/load and checkpoints with versioned files and atomic write; camera follow with dead zone, bounds, and transitions; minimal retained UI for HUD and menus with gamepad focus navigation; simple particle emitter.
- **Excluded:** scripting, dialogue systems, localisation tooling, networking.
- **Dependencies:** P08, P09, P10, P11.
- **Verification:** unit tests for each system; save-file corruption and version tests; rebinding round-trip; UI navigation tests through the fake platform.
- **Acceptance:** all tests green; an interrupted save (simulated failure between write and rename) leaves the previous save intact.
- **Delivery:** branch `feat/production-readiness-p12-gameplay2d`; expected split into `p12a-input-actions`, `p12b-animation-state`, `p12c-save-ui`, each published with its own PR.
- **Risk/effort:** Large. Risk: scope creep — every item must be used by the P13 slice or be cut.
- **Delivery (owner override):** combined branch `feat/production-readiness-p12-p13-gameplay-slice` with P13, published with [#14](https://github.com/NovrusShehaj/2D-3D-GameEngine/pull/14) (stacked on #11); the p12a/b/c split is superseded for this execution.
- **Status (2026-11-16):** **PARTIALLY COMPLETE** — every scope item is implemented, used by the P13 slice, and verified locally; hosted CI, review, and merge are open.

#### P12 execution record

| Scope item | Result |
| --- | --- |
| Input action maps | `ActionMap`: Button/Axis actions over keys, mouse buttons, gamepad buttons and axis halves; per-action dead zones with rescaling; values quantized to 1/127; taps and re-presses produce edges; runtime rebinding capture with cancel key and post-capture suppression; transactional `GameEngine.InputBindings` v1 files; `ActionLatch` (each edge to exactly one tick); `ActionRecording` (RLE, strict transactional parser); `InputNames`. |
| Loop integration | `Application::ProcessInput(dt)` after input/window events and before the frame's fixed steps; skipped on paused/minimized frames. |
| Sprite animation | `AnimationClip`, `SpriteAnimator` (rate-independent, bounded for large dt), `AnimationStateMachine` (float/bool params, triggers, any-state, wait-for-finish). |
| Game-state stack | `GameStateStack` with deferred push/pop/replace/clear, pause/resume hooks, overlays, update blocking, reentrancy guard. |
| Save/load, checkpoints | `SaveData`/`SaveFile` (`GameEngine.Save` v1, key-ordered, FNV-1a checksum, exact 64-bit ints, newer versions refused, `.bak` fallback); `WriteFileAtomic` (temp + fsync + backup + rename + directory fsync); `DefaultSaveDirectory`; `CheckpointTracker`. |
| Camera follow | `CameraFollow`: dead zone, exponential smoothing, bounds clamp (centres small levels), eased transitions. |
| UI | `UI::Canvas` (panels, labels, buttons, progress bars; spatial focus navigation with explicit overrides and wrap; pointer hover/click) and `UI::UIRenderer`. |
| Particles | `Render2D::ParticleEmitter`: fixed capacity, seeded xorshift, burst/continuous emission, colour/size over life. |
| Decisions | [ADR 0006](../docs/adr/0006-gameplay-framework.md). |

| Acceptance check | Result | Evidence |
| --- | --- | --- |
| Unit tests for each system | pass: 19 `gameplay` cases (104 EngineTests cases in total) in five configurations | `evidence/p12-p13/*-ctest.log` |
| Save corruption and version tests | pass: checksum/truncation/type/format/version cases; backup fallback; newer primary never replaced by an older backup | `GameplayTest.cpp` |
| Rebinding round trip | pass: unit round trip plus Title → Controls → rebind → play → reload through the fake platform | `GameplayTest.cpp`, `PlaythroughTest.cpp` |
| UI navigation through the fake platform | pass: keyboard, stick (dead zone), d-pad and A button drive focus and activation | `gameplay.ui_navigation_through_fake_platform` |
| Interrupted save leaves the previous save intact | pass: failure after the temp write and a simulated crash after the backup copy both keep the previous file; stale temp ignored | `gameplay.interrupted_save_preserves_previous_file` |
| Hosted CI / Windows / macOS | **not met** — Actions do not start (B2); no runner execution | `evidence/p12-p13/ci-status.log` |

### Phase 13 — 2D vertical slice, packaging, and Release Gate A

- **Objective:** prove T1 with a shippable sample and declare the 2D foundation production-ready. **Priority:** P1. **Class:** production-critical for the 2D claim.
- **Scope:** `samples/Platformer2D` (two levels built in Tiled, menu, pause, checkpoint, save, enemies, collectibles, audio, gamepad and keyboard); game packaging (binary + asset pack, relative asset root) for Linux, Windows, macOS; scripted playthrough test driven by recorded input through the fake platform; performance capture in CI; user documentation (getting started, API overview, tutorial building a minimal platformer); release notes; `1.0.0-2d` or `0.x` tag per owner decision.
- **Excluded:** new engine features (anything missing becomes a bug against its phase, not slice scope).
- **Dependencies:** P00–P12 merged.
- **Verification / acceptance:** Gate A checklist in §12.1.
- **Delivery:** branch `feat/production-readiness-p13-slice2d-gate-a`, published, one PR with a gameplay recording and the completed Gate A checklist.
- **Risk/effort:** Large. Risk: integration reveals design faults late — mitigated by the early-slice rule in §13.4.
- **Delivery (owner override):** same combined branch and [#14](https://github.com/NovrusShehaj/2D-3D-GameEngine/pull/14) as P12; gameplay recording `evidence/p12-p13/lumen-leap-demo.mp4`; Gate A checklist in the PR and §12.1.
- **Status (2026-11-16):** **PARTIALLY COMPLETE** — the slice, playthrough test, Linux package, documentation, and release notes are done and verified locally; Windows/macOS packages, hosted CI performance capture, the owner's version/tag decision, independent tutorial execution, and review/merge are open. **Release Gate A is NOT PASSED** (§12.1 record).

#### P13 execution record

| Scope item | Result |
| --- | --- |
| `samples/Platformer2D` | "Lumen Leap": two levels (160 and 180 tiles), title/controls/pause/level-clear/victory states, 3 checkpoints with save + continue, 11 stompable enemies, 55 ember coins, music + 7 effects, keyboard/gamepad with in-game rebinding, HUD, banner, parallax backdrop, particles, interpolated rendering. Game logic is the `PlatformerCore` library shared with the tests. |
| Content | Generated by `samples/Platformer2D/tools/generate_assets.py` (original art/audio; validated layouts); levels are Tiled 1.10 JSON maps with embedded tilesets and object layers. **Disclosure:** authored as code, not edited in the Tiled GUI. |
| Packaging | `scripts/package_platformer.py`: folder with executable, `assets/`, LICENSE, THIRD_PARTY.md, notices, README; tar.gz/zip + SHA-256; static C++ runtime and `$ORIGIN/lib` rpath on Linux; `--verify` runs the demo from a fresh directory. Linux only verified. |
| Scripted playthrough | `PlatformerPlaythrough`: raw key events recorded by a scripted autopilot replay through the fake platform; every one of 3,125 ticks consumes exactly the recorded `ActionFrame`; both levels completed; hash `52398224607917ae`. |
| Performance capture | `--perf-csv` frame CPU/interval capture; CI `platformer` job definition records it on llvmpipe; local baselines in evidence. No reference machine (Q9). |
| Documentation | [getting started](../docs/getting-started.md), [API overview](../docs/api-overview.md), [tutorial](../docs/tutorial-platformer.md) (snippets checked against the compiled `samples/TutorialPlatformer`), header contracts, release notes in [release](../docs/release.md), CHANGELOG. |
| Engine defects found and fixed | Physics2D edge-touch trigger events and seam ray misses; AssetManager linear-only textures (`SetTextureFilter`); nearest-texture atlas bleed (1/64-texel inset); missing `CharacterController::Launch`; ActionMap re-press edges; replay end-tick dependence on frame timing. Each has a regression test or image check. |
| Version/tag | Not created: owner decision (`1.0.0-2d` vs `0.x`) is pending and tags are made only from `main` after the gates pass. |

---

### Phase 14 — 3D rendering foundation

- **Objective:** draw lit, textured 3D models. **Priority:** P2. **Class:** feature-enabling.
- **Scope:** depth buffer and state; `Mesh`, `Material`, perspective `Camera3D`; glTF 2.0 import (cgltf) for meshes, materials, textures, node hierarchy; metallic-roughness PBR with directional and point lights (forward); sRGB-correct textures and HDR framebuffer with tone mapping; Transform3D and hierarchy components in the scene; mipmaps and anisotropy.
- **Excluded:** shadows and post-processing beyond tone mapping (P15), skinning (P17), deferred/clustered lighting (P24).
- **Dependencies:** Gate A (P13); P06, P07, P09.
- **Verification:** image tests against reference renders of standard glTF sample models; import tests over valid and malformed files under ASan; GPU-resource leak counters.
- **Acceptance:** reference scenes within tolerance; no sanitizer findings on the malformed corpus.
- **Delivery (owner combined-branch override):** published `feat/production-readiness-p14-p15-render3d-lighting`, [draft PR #12](https://github.com/NovrusShehaj/2D-3D-GameEngine/pull/12). The original P14/P15 branch/sub-PR split is superseded for this execution; dependency, formatting-only and implementation commits remain separated for review.
- **Risk/effort:** Very Large.


**Execution record (2026-11-16): implementation/local verification COMPLETE;
overall PARTIALLY COMPLETE.** The owner requested proceeding with P14–P15;
Gate A is explicitly still open, not waived or represented as passed.

- [x] Engine-owned Vec3/quaternion/matrix math, perspective Camera3D and frustum;
  GPU Mesh/Model, depth targets/state, glTF materials and active node transforms.
- [x] Pinned MIT cgltf importer with asset-root/symlink confinement, bounded C
  allocator/output, accessor alignment/range validation and contained file callbacks.
  Tests cover GLB/external/data-URI buffers, PNG in external/data-URI/GLB sources,
  sparse vertices/indices, hierarchy, malformed bounds/cycles/overflow/mutations.
- [x] Metallic-roughness GGX direct PBR; directional/point lights, base/MR/normal/AO/
  emissive maps, alpha modes and negative-scale winding; sRGB colour/linear data,
  mipmaps, sampler state, optional clamped anisotropy; HDR RGBA16F and tone mapping.
- [x] Transform3D/Hierarchy scene components, cycle-safe parenting and world matrices;
  v2 scene serialization for 3D, readable and byte-compatible v1 2D output.
- [x] Independent CPU ray-traced Khronos cube references for metal/dielectric/mixed
  materials (mean RGBA errors <0.003/255), plus textured MetalRoughSpheres captures.
  Full five-config matrix: 11/11 each; final focused checks: 3/3 each. Instrumented
  importer/malformed corpus clean under GCC/Clang ASan+UBSan with leak detection.
- [x] GPU counts return to zero; GL state restore, 59 independent public headers,
  relocated installed consumer and extracted-source import/image tests (2/2).
- [x] Usage/migration, licence attribution/checksums, ADR 0004, CHANGELOG, CI 3D
  sanitizer path, sample and recording. Inherited formatting is isolated separately.
- [ ] Gate A/P13 and predecessor review/merge; main-based draft currently includes
  unmerged ancestry. Use the scoped comparison before prerequisites are resolved.
- [ ] Hosted Linux/Windows/macOS compiler/driver execution and PR review/merge.

Exact importer/renderer limits and explicit unsupported features are documented
in [ADR 0004](../docs/adr/0004-render3d.md) and [3D usage](../docs/render3d.md).
Static triangle meshes are supported; skinning/morph animation is deferred to P17.
Evidence: [P14–P15](evidence/p14-p15/README.md). No new 3D physics/editor scope.

### Phase 15 — 3D lighting, shadows, post-processing, and visibility

- **Objective:** conventional-game visual baseline and basic scalability. **Priority:** P2. **Class:** feature-enabling.
- **Scope:** cascaded shadow maps for one directional light, shadowed spot lights; skybox and image-based ambient lighting; post chain (bloom, FXAA, colour grading); frustum culling with bounding volumes; static-mesh instancing; GPU timer queries and a frame-statistics API.
- **Excluded:** occlusion culling, GI, screen-space reflections (P24).
- **Dependencies:** P14.
- **Verification:** image tests; culling unit tests (known camera/volume cases); draw-call counts asserted for a culled scene.
- **Acceptance:** tests green; shadow acne/peter-panning within documented bias settings on reference scenes.
- **Delivery (owner combined-branch override):** same published branch and draft PR #12 as P14, with `Scene3D` recording and scoped comparison from `c85deba`. No prerequisite branch publication or merge.
- **Risk/effort:** Large.


**Execution record (2026-11-16): implementation/local verification COMPLETE;
overall PARTIALLY COMPLETE.**

- [x] Three directional cascades (blended log/linear split distances, world-texel
  snapping, bounded caster extrusion), up to four independently shadowed spots,
  3x3 PCF and receiver-plane bias correction.
- [x] Skybox and image-based ambient: six-face linear radiance input, diffuse
  convolution, GGX roughness mips and split-sum BRDF LUT; environment changes are
  tested separately from background rendering.
- [x] HDR bright-pass/separable bloom, FXAA, exposure/tone mapping and lift/gamma/
  gain/saturation grading, with independent output-changing toggle checks.
- [x] Frustum AABB/sphere culling, conservative transformed bounds, static mesh
  instancing and alpha sorting; asserted 3 submitted / 2 visible / 1 culled /
  1 instanced draw for 2 instances (2 draws with instancing disabled).
- [x] Four-slot nonblocking GPU timestamp ring; frame-correlated CPU/GPU statistics,
  query resource accounting and clean teardown; integrated Scene3D sample.
- [x] Reference scene biases: constant 0.0005, slope 0.002, 512px maps, far=30,
  ten-unit caster extrusion and receiver-plane PCF allowance. Outside-footprint
  acne: 0 pixels (limit 10 with 3-pixel PCF border); spotlight: 58 shadowed pixels
  (minimum 20). Images reviewed; tolerances apply to the documented scenes/scales.
- [x] Frozen image references and functional depth/alpha/sRGB/IBL/post/state checks
  pass in all five local configurations; all GPU resources, including queries,
  return to baseline. No sanitizer findings in final scope checks.
- [ ] P14/Gate A prerequisites, hosted supported-platform image runs and review/merge.

Evidence, software-renderer recording and exact commands:
[P14–P15](evidence/p14-p15/README.md). [Reference provenance/tolerances](../tests/render3d/references/README.md).
No occlusion culling, GI, SSR, deferred lighting or skeletal animation is added.

### Phase 16 — 3D physics integration

- **Objective:** rigid bodies, queries, and a character controller in 3D. **Priority:** P2. **Class:** feature-enabling.
- **Scope:** Jolt Physics integration behind `Physics3D/` (ADR confirming §5.5); shapes, static/kinematic/dynamic bodies, layers, constraints, CCD option, ray/shape casts, overlap queries; character controller; transform sync on fixed step with render interpolation; debug draw; basic 3D spatial audio (position, attenuation) through miniaudio.
- **Excluded:** vehicles (P23), destruction, cloth, custom solver.
- **Dependencies:** P04, P09, P14.
- **Verification:** regression scenes (stack stability, fast projectile vs. thin wall with CCD, character on stairs/slopes), deterministic on one platform; performance baseline recorded.
- **Acceptance:** regression scenes pass at multiple render rates; no leaks at shutdown.
- **Delivery:** owner override: combined branch `feat/production-readiness-p16-p17-physics-animation`, one stacked PR with P17 and recording; publication tracked above.
- **Risk/effort:** Large. Risk: Jolt's internal job system and allocator — use its defaults first; do not couple to P20.


**Execution (2026-11-16): implementation/local acceptance complete; overall PARTIALLY COMPLETE.**

- [x] Jolt 5.6.0 pinned/hash-verified behind engine-owned `Physics3D/`; default
  allocator, temporary allocator and Jolt thread pool; ADR 0005 confirms §5.5.
- [x] Box/sphere/capsule/cylinder/hull/static triangle-mesh shapes; static,
  kinematic/dynamic bodies; 32-layer matrix; fixed/distance/hinge constraints;
  opt-in CCD; masked/ignored ray, convex shape cast and overlap queries.
- [x] Capsule character grounding/jump/stairs/slope limits/platform carry;
  fixed-step updates, previous/current interpolation, root Transform3D sync
  and optional collider-line rendering through the existing 3D renderer.
- [x] miniaudio spatial voices/listener with panning/inverse attenuation,
  pre-start configuration, existing bus/focus/null/shutdown policies.
- [x] Stack stability and 500 m/s projectile against 0.02 m wall, character
  stair/walkable/steep-slope regressions and identical replay traces at
  30/60/144/irregular uncapped render schedules; shutdown/leak checks.
- [x] 1,000 dynamic boxes/300 fixed steps local Release CSV baseline and
  sample recording; CI captures the same workload without a speculative budget.
- [ ] P14 acceptance/merge and its Gate A prerequisite; hosted supported-OS
  checks; physical audio per OS; review/cooling period and merge.

Limits: single control thread, Y-up metres, frozen layers after first object,
root-entity sync, 1,000 m/s body velocity cap, documented CCD regression range;
Jolt default contact slop 0.02 m. No vehicles, cloth, destruction or P20 coupling.
Detailed commands/results and recording: [evidence](evidence/p16-p17/README.md).
Contracts: [physics/animation guide](../docs/physics-animation3d.md),
[ADR 0005](../docs/adr/0005-physics-animation3d.md).

### Phase 17 — Skeletal animation

- **Objective:** animated characters. **Priority:** P2. **Class:** feature-enabling.
- **Scope:** skeleton and skin import from glTF; GPU skinning; clip sampling; cross-fade and 1D/2D blend spaces; animation state machine with parameters and events; root motion (optional flag).
- **Excluded:** IK, retargeting, animation compression, layered additive animation (P23/P24).
- **Dependencies:** P14.
- **Verification:** pose unit tests against known keyframes; image tests of sampled poses; state-machine transition tests.
- **Acceptance:** tests green; 100 skinned characters render in the reference scene (count recorded, not gated until Q9).
- **Delivery:** owner override: combined branch `feat/production-readiness-p16-p17-physics-animation`, one stacked PR with P16; publication tracked above.
- **Risk/effort:** Large.


**Execution (2026-11-16): implementation/local acceptance complete; overall PARTIALLY COMPLETE.**

- [x] Bounded glTF skin/inverse-bind/joint-weight and STEP/LINEAR/CUBICSPLINE
  TRS clip import through the existing asset-root/cgltf path; transactional
  rejection of unsupported/malformed data, with eight new malformed fixtures.
- [x] GPU skin palettes on GL 3.3 texture buffers, distinct per-instance poses,
  animated conservative bounds and matching skinning in main/shadow passes.
- [x] Known-key pose sampling, shortest-path quaternion interpolation, crossfade
  including interruptions, 1D/explicit-triangle 2D spaces, parameter state
  machine/exit time, bounded named events and optional translation root motion.
- [x] Analytic pose/transition/event/root tests; four GPU sampled-pose images
  against CPU-deformed geometry, including blended vertex influences.
- [x] Reference scene asserts **100 visible skinned characters**, **one main
  mesh draw**, **7,200 triangles** and zero GPU resources after teardown.
  Timing/count is recorded, with no Q9 frame-time gate.
- [x] Integrated PhysicsAnimation3D sample, documentation, licences/checksums,
  source archive and relocated installed-consumer/public-header checks.
- [ ] P14 acceptance/merge/Gate A; hosted supported-OS/driver checks and
  review/cooling period/merge.

Limits: four influences/vertex, 128 joints/skin, 16,384 matrices/frame; no morph
weights, IK, retargeting, compression or additive layers. Clip events are
engine-authored because standard glTF has no named event channel. Rig/clips
must remain immutable and outlive their Animator. Root extraction is translation
only and opt-in. Exact verification: [evidence](evidence/p16-p17/README.md).

### Phase 18 — 3D vertical slice and Release Gate B

- **Objective:** prove T3. **Priority:** P2. **Class:** production-critical for the 3D claim.
- **Scope:** `samples/Scene3D`: third-person character in a small level with physics props, lights and shadows, animated character, triggers, audio, UI, save/load; packaging on three OSes; scripted run; performance capture; documentation and tutorial; release.
- **Dependencies:** P14–P17, P19.
- **Verification / acceptance:** Gate B checklist in §12.2.
- **Delivery (owner combined-branch override):** published `feat/production-readiness-p18-p19-slice3d-devtools` together with P19, one PR ([draft PR #15](https://github.com/NovrusShehaj/2D-3D-GameEngine/pull/15)) with the recording and the §12.2 checklist. The branch starts from P16–P17 (#13) and merges the final P12–P13 branch (#14).
- **Risk/effort:** Large.

#### P18 execution record (2026-11-17): implementation/local verification COMPLETE; overall PARTIALLY COMPLETE; Gate B NOT PASSED

| Scope item | Result |
| --- | --- |
| `samples/Scene3D` | "Lantern Yard": third-person skinned humanoid (idle/walk/run `SkeletalStateMachine`), Jolt `CharacterVirtual` with jump and steps, camera turned by Q/E or the right stick and kept out of walls by `RayCast`; 28 x 28 m walled courtyard with steps and a platform, six dynamic props plus the puzzle crate, barrels, a kinematic gate opened by a pressure-plate `Overlap` trigger, three lantern triggers, an exit trigger; sun with cascaded shadows, point lights for lit lanterns and lamps, spot light over the exit, procedural sky for IBL; spatial hum/chime/gate audio, wind loop, footsteps; title/pause/victory menus and HUD (`UI::Canvas`); checksummed checkpoint saves with CONTINUE and pause-menu SAVE AND QUIT. Game logic is the `Scene3DCore` library shared with the tests. The P15 renderer demo previously named `Scene3D` is now `RenderShowcase3D`. |
| Content | `samples/Scene3D/tools/generate_assets.py` (deterministic, `--check`): level as scene JSON v2 (`Tag` + `Transform3D`; tag = kind), synthesized audio; the humanoid is the engine-authored P17 fixture. **Disclosure:** the level is authored as code and the demo recording comes from a scripted autopilot, not a human. |
| Scripted run | `Scene3DPlaythrough`: 92 recorded key events through the fake platform; all 1,136 ticks consume the recorded `ActionFrame`; three lanterns, gate, pause, jump, camera turn, victory; hash `08988ac32c9ef09a`, identical at 30/60/144/1000 FPS, in the real Debug and Release binaries (`scene3d-replay-graphics`) and in the package. Continue-from-save and pause-menu save checks. |
| Soak | 30 simulated minutes: 95 playthroughs, identical asset/voice/entity/body counts at every loop, recorded hash every loop. 30 wall-clock minutes of the real Release binary (04:39–05:09 UTC): 57,031 frames, 95 playthroughs, exit 0, zero live assets/voices/GPU objects/memory backings. |
| Performance capture | `--perf-csv` records CPU, interval, GPU, draw calls, triangles per frame; DevUI shows CPU scopes and GPU timers. Local Intel UHD 620 (window sized by the tiling WM): GPU p99 29–30 ms, CPU p99 3.4–4.0 ms, interval p99 29–31 ms. No reference machine (Q9). |
| Packaging | `scripts/package_sample.py --sample scene3d` (generalized from P13): stripped executable, assets, licences incl. Jolt/cgltf; `--verify` checks no development files, no ImGui code, `ldd`, and plays the demo to victory from a fresh directory. Linux only. |
| Documentation | [3D tutorial](../docs/tutorial-3d.md) with the compiled `samples/Tutorial3D` (snippet-checked, smoke-tested), getting-started 3D section, API overview 3D/devtools sections, [developer tools](../docs/devtools.md), [ADR 0007](../docs/adr/0007-developer-tools.md), release notes, CHANGELOG, THIRD_PARTY. |
| Release | Not tagged: Gate B is not passed (§12.2 record) and tags are made only from `main`. |

Evidence: [P18–P19](evidence/p18-p19/README.md).

### Phase 19 — Developer tools

- **Objective:** make the engine debuggable and content iteration fast. **Priority:** P2 (may start after P08; required before P18). **Class:** feature-enabling.
- **Scope:** optional `DevUI` target using Dear ImGui (excluded from shipping builds by option); overlay with frame time graph, CPU scopes, GPU timers, draw calls, memory budgets, log console; entity/scene inspector with edit and save; asset hot reload for textures, shaders, scenes; collider/physics debug toggles.
- **Excluded:** full level editor, visual scripting, asset-store features.
- **Dependencies:** P08, P09 (inspector), P07 (hot reload).
- **Verification:** build with and without `DevUI`; shipping build contains no ImGui symbols; hot-reload tests (modify file → handle content changes, no leaks).
- **Acceptance:** both build variants green in CI; reload round-trip test passes.
- **Delivery (owner combined-branch override):** published with P18 on `feat/production-readiness-p18-p19-slice3d-devtools` ([draft PR #15](https://github.com/NovrusShehaj/2D-3D-GameEngine/pull/15)); engine pieces, DevUI and sample wiring are separate commits.
- **Risk/effort:** Medium–Large.

#### P19 execution record (2026-11-17): implementation/local verification COMPLETE; overall PARTIALLY COMPLETE

- [x] Optional `GameEngine::DevUI` (Dear ImGui v1.91.9b pinned by commit + SHA-256, `ENGINE_BUILD_DEVUI` default OFF, `devui` presets, not installed, header has no ImGui types). Input from `InputSystem`, drawing through `RenderDevice`; no `imgui.ini`.
- [x] Overlay: frame-time graph, CPU scopes (`ENGINE_PROFILE_SCOPE`, Application loop instrumented), GPU timers (`Render::GpuTimer` frame time + Renderer3D passes), 2D/3D draw calls, triangles, culling, frame-arena/pool budgets, live GPU/asset/voice/entity/body counts, log console (`Log::History`) with level/text filters.
- [x] Scene inspector: entity list, Tag/Transform2D/Transform3D (Euler)/Sprite/Camera/Hierarchy editors, add/destroy, Save callback. In Scene3D it edits the level file; Save refuses unloadable edits.
- [x] Hot reload: `AssetManager::Reload` in place (handles stay valid; failure keeps old content), polling `HotReloader`, `WatchShader` (previous program kept on compile error), `WatchScene` (validated first); Scene3D rebuilds its level from a saved file keeping progress.
- [x] Collider/physics debug toggles (2D and 3D collider drawing, pause, single step), F1 toggle, `--devui`; never active during replays.
- [x] Build with and without DevUI: 8 local configurations (GCC/Clang Debug, Release, ASan+UBSan; DevUI GCC, GCC ASan+UBSan, Clang) green; `check_no_imgui.py` finds no ImGui in `libEngine.a` (either variant), the Release samples or the packages, and finds it in DevUI artefacts (positive control).
- [x] Reload round trip: unit tests (text/JSON/scene, failure retention, stale handles), `hot-reload-graphics` (texture and shader on a real context, 26 texture reloads and 24 shader recompiles with no GL object growth), `devui-scene3d-inspector` (inspector edit → Save → file → hot reload → running game).
- [ ] "Both build variants green in CI": the `devui` and `scene3d` jobs are defined but hosted Actions do not start (billing, B2). Review/merge open.

Evidence: [P18–P19](evidence/p18-p19/README.md).

---

### Phase 20 — Job system and asynchronous asset loading

- **Objective:** remove main-thread stalls; prerequisite for streaming. **Priority:** P3. **Class:** advanced.
- **Current evidence of need:** owner explicitly approved P22 on 2026-11-17, satisfying the alternative trigger. No measured pre-P20 simulation/load bottleneck is invented. Gate B remains open; the owner requested implementation ahead of that prerequisite.
- **Scope:** work-stealing or simple pooled job system; async asset decode with main-thread GPU upload budget per frame; thread-safety audit of logger, asset cache, memory; TSan CI job for the whole suite.
- **Excluded:** multithreaded rendering, parallel ECS scheduling.
- **Dependencies:** Gate B.
- **Verification:** TSan clean; stress tests with randomised load/unload; frame-time capture shows no load hitch above the agreed budget.
- **Delivery (owner override):** combined branch `feat/production-readiness-p20-p22-jobs-scripting-streaming`, published, [#16 draft](https://github.com/NovrusShehaj/2D-3D-GameEngine/pull/16).
- **Risk/effort:** Large. Risk: data races — TSan is a hard gate.

#### P20 execution record (2026-11-17): implementation/local acceptance COMPLETE; overall PARTIALLY COMPLETE

- [x] Bounded pooled jobs, future exception propagation, queue rejection and draining shutdown. Jobs cannot block on their own pool.
- [x] Async text/JSON/image/audio/model CPU decode; owner-only typed cache/GPU publication; cached-hit fast path, cancellation and reference transfer; count/byte/time admission and visible non-preemptible overruns.
- [x] Thread-safety audit: atomic logger level and serialized persistent sink state; owner-confined cache/global frame arena/profiler; independently owned worker allocators with atomic backing count; thread-local image orientation; bounded JSON/model accounting. Cache generations survive shutdown/reuse.
- [x] Randomized load/cancel/take/release stress, concurrent logging/allocators/image decode, malformed/deep JSON, cache generations and bounded shutdown tests.
- [x] Whole-suite TSan CI job including real GL/DevUI/audio/Jolt. Local TSan exposed and fixed Jolt completion publication using the exact upstream backport; unpatched functional regression fails, patched regression and intentional-race detector control pass as expected. Mesa raster workers alone are isolated with `LP_NUM_THREADS=0`; no race suppressions or engine worker disablement.
- [x] Final **30/30 whole-suite TSan** pass (DevUI/GL/audio/physics included), plus GCC/Clang Debug, Release, ASan/UBSan and DevUI matrix: **255 executions, no skips**. Strict hardware-driver async capture peaks at **1.05574 ms <=2 ms**, 11 publications, zero GPU objects. [Raw evidence](evidence/p20-p22/README.md).
- [ ] Gate B, hosted execution and review/merge/cooling: open. ADR 0008 and docs/jobs-scripting-streaming.md define limits and ownership.

### Phase 21 — Scripting / gameplay extension (optional)

- **Objective:** faster gameplay iteration without recompiling. **Priority:** P3. **Class:** optional. Proceed only on an owner decision (Q6) backed by evidence that C++ iteration time is a bottleneck.
- **Scope (approved 2026-11-17, Q6):** ADR (Lua vs. alternatives), bindings for scene/input/audio/physics queries, sandboxing of file and OS access, error containment, hot reload.
- **Dependencies:** P09; ideally P19.
- **Verification:** binding tests; script error cannot crash the host; malicious-script corpus cannot escape the asset root.
- **Delivery (owner override):** combined branch `feat/production-readiness-p20-p22-jobs-scripting-streaming`, published, [#16 draft](https://github.com/NovrusShehaj/2D-3D-GameEngine/pull/16).
- **Risk/effort:** Large.

#### P21 execution record (2026-11-17): implementation/local acceptance COMPLETE; overall PARTIALLY COMPLETE

- [x] Owner explicitly changed Q6 to Lua and requested iteration evidence. Actual C++ gameplay translation-unit compilation measured 4.376–4.623 s (three quieter Release runs, no link/restart time), with Lua source reload measured inside the host. Earlier 8.34–10.69 s compiler measurements under concurrent build load are retained as diagnostics. This is a concrete iteration cost, not a universal language speedup claim.
- [x] ADR 0009 chooses private Lua 5.5.1 (MIT, official archive SHA256; unmodified vendored source), C++ VM unwinding, owner confinement and a restricted library whitelist.
- [x] Scene/input/audio/3D physics-query/root-confined read bindings; memory/source/instruction/entity/voice caps, contained errors and staged hot reload. Failed reload preserves live state/resources; successful replacement releases owned entities/voices.
- [x] Binding checks including explicit destroy/stop, malicious corpus (OS/file/package/load/loop/recursion/memory/path/symlink attempts), stale handles, failed reload and repeated-reload cleanup. The sandbox is a language/API boundary, not process isolation against unknown native VM flaws. Upstream semantic limitations are recorded in THIRD_PARTY.md.
- [x] Final nine-configuration matrix passes. Cached-audio payload limits also hold after host-side source replacement: the new regression fails against the previous installed library, then passes in all eight GCC/Clang configurations and the final repeated 30-test whole-suite TSan run (`6db77ee`). Final source/relocated-consumer checks pass. Quiet Release gameplay compile: **4.376–4.623 s**, median **4.473 s**, source-only (three runs); in-host Lua reload **0.045205 ms**, **20 malicious cases rejected**, 208 successful loads/reloads, 14,546 retained VM bytes. These are different module workloads, not a universal language speedup. [Evidence](evidence/p20-p22/README.md).
- [ ] Hosted CI, supported-OS acceptance and review/merge/cooling: open.

### Phase 22 — Large-world systems: streaming, LOD, terrain

- **Objective:** worlds larger than memory. **Priority:** P3. **Class:** advanced.
- **Scope:** world partition into cells with streaming volumes and hysteresis; asset cooking and packed archives; mesh LOD and HLOD selection; heightfield terrain with LOD and physics collision; origin rebasing for large coordinates; streaming budgets and telemetry.
- **Dependencies:** P20, Gate B.
- **Verification:** automated fly-through with memory ceiling and hitch budget assertions; cell load/unload soak test (hours) with zero leak growth.
- **Delivery (owner override):** combined branch `feat/production-readiness-p20-p22-jobs-scripting-streaming`, published, [#16 draft](https://github.com/NovrusShehaj/2D-3D-GameEngine/pull/16); dependency and feature changes have separate reviewable commits.
- **Risk/effort:** Very Large.

#### P22 execution record (2026-11-17): implementation/local acceptance COMPLETE; overall PARTIALLY COMPLETE

- [x] Deterministic versioned packed archives and cooker; bounded root-confined inputs, ranges/checksums and two-pass generated publication. `AssetCooker --terrain-grid` produces the own-authored reference world.
- [x] Cell partition, up to eight XZ volumes, load/unload hysteresis, distance priority, cancellation, failed-cell quarantine, reservations and telemetry; owner backend publication/rebasing.
- [x] Error-based mesh LOD and hysteresis, one-level static prop HLOD, terrain skirts, full-resolution Jolt heightfield collision, double global coordinates and origin rebasing. Generic arbitrary-mesh simplification/octrees are not implied by this selection baseline.
- [x] Owner-agreed reference: this Intel i7-8665U/UHD 620 Linux workstation; **128 MiB nominal streamed CPU/GPU/physics payloads plus reservations**, **2 ms/frame main-thread streaming work**. Catalog/STL/driver/OS overhead and unrelated game memory are excluded from that payload ceiling; no total-RSS or hard-real-time promise is made.
- [x] CPU geometry/collision/rebase and malformed archive/cell checks; small-ceiling/hysteresis/cancel/retry/throwing-backend/quarantine tests; actual async/GPU LOD/HLOD images and fly-through lifecycle checks, including failed initialization before context teardown.
- [x] Initial long paused soaks exposed Jolt broadphase retired-node exhaustion. A fresh-symbol reproduction identified the out-of-nodes assertion; periodic maintenance fixes it. A 30,000-load paused regression passes. Failed runs are diagnostics, not two-hour passes.
- [x] Corrected **real two-hour** load/unload/rebase soak from an immutable fingerprinted binary: **7,200.02 s, 355,366 updates, 54,142 loads, exit 0**. Additional **ASan/UBSan 3,600.02 s / 27,072 loads**, exit 0, no sanitizer/leak findings. Both assert zero final resident/pending cells, bytes/reservations and physics bodies; peak 11 cells / 5,519,716 nominal bytes. Monitored RSS plateaus at 42,147,840 bytes (last 60 samples identical); initial 557,056-byte allocator/page warmup is retained. CPU/Jolt soaks are separate from the real-GL fly-through. Stress timing maxima/overruns (25.2871 ms/176 Release; 11.4044 ms/211 ASan) are recorded transparently and are not the strict reference benchmark.
- [x] Final Release hardware-driver strict-budget fly-through: **1,201 frames, 390 loads, two rebases**, all three terrain LODs plus near/HLOD; peak **0.928506 ms <=2 ms**, **10,363,896 bytes <=128 MiB**, zero bodies/GPU objects at shutdown. Recording and nine-configuration matrix pass ([evidence](evidence/p20-p22/README.md)). Timing overruns during concurrent sanitizer/compiler load remain visible in diagnostic soak logs; the agreed reference workload is measured separately.
- [ ] Gate B, hosted execution, supported-OS acceptance and review/merge/cooling: open. No Gate C or release claim.

### Phase 23 — Vehicles, navigation, and AI

- **Objective:** sandbox gameplay systems. **Priority:** P3. **Class:** advanced.
- **Scope:** wheeled vehicles with suspension via Jolt's vehicle constraints; navigation mesh generation and pathfinding (Recast/Detour) with streaming-cell awareness; behaviour framework (state machines or behaviour trees — ADR); crowd/traffic simulation with LOD; IK for foot placement.
- **Dependencies:** P16, P17, P22.
- **Verification:** vehicle regression scenes (stability at speed, jumps, slopes); pathfinding correctness tests; N-agent performance baseline.
- **Delivery:** branch family `p23a-vehicles`, `p23b-navigation`, `p23c-ai`, each published with its own PR.
- **Risk/effort:** Very Large.

#### P23 execution audit (2026-11-18): code PRESENT; PARTIALLY COMPLETE

- [x] Jolt wheeled-vehicle constraints, suspension/wheels, controls/interpolation and CCD; tiled Recast/Detour/crowd; behaviour trees, traffic/crowd LOD and analytic foot IK are implemented with tests.
- [x] Recast v1.6.0 commit/hash, zlib notice and checked local proximity-hash fix present. ADR 0010 and usage docs exist in the working tree, partly untracked. Fresh valid-input vehicle/nav/AI/IK checks are included in the audit's 8/8 ASan and 8/8 TSan subset; later sandbox edits are separately inventoried.
- [ ] **AUD-01:** navigation cancellation/admission accounting and rejected-submission handling are incomplete. The probe queues 32 jobs despite maxPending=1 while reporting zero pending.
- [ ] Review the later scoped Recast warning suppression in `cmake/RecastDependency.cmake` (added externally during the audit, after its builds) and run the final stable-tree full matrix. Retain original diagnostics; no blanket warning-free/full TSan claim from subset passes.
- [ ] The combined local branch `feat/production-readiness-p23-p25-sandbox-gate-c` is not published and has no PR. Gate B, supported-OS/hosted execution and review/merge remain open. ADR 0010 records the combined-branch decision; this audit does not publish or merge work.

#### P23 completion record (2026-11-18, after the audit): local implementation/acceptance COMPLETE; overall PARTIALLY COMPLETE

- [x] **AUD-01 fixed** (`c9c4cf9`). Cancelled builds are retired and stay counted until their job finishes; geometry is dropped when a queued build is cancelled; the sandbox retries on backpressure. Regression: `CancellationChurn`; the audit probe no longer reproduces.
- [x] Vehicle regression scenes (speed, braking, steering, jump, 15° slope, wall impact, determinism), path correctness, crowd/traffic LOD and IK tests pass in all nine final-matrix configurations (327/327 at `50d29c9`), including whole-suite TSan 38/38.
- [x] N-agent baseline: DetourCrowd LOD mean 0.154/0.401/0.590/0.824 ms at 100/250/500/1000 agents; traffic 0.008/0.068/0.220 ms at 100/250/500 cars, min gap 2.46 m. These are measurements, not agreed targets.
- [x] Recast warning dispositioned (scoped to the vendored target; 0 warnings). ADR 0010 and the sandbox guide are committed.
- [ ] Gate B prerequisites, an agreed agent count and frame time (C5), hosted CI (refused by billing ([run 83](https://github.com/NovrusShehaj/2D-3D-GameEngine/actions/runs/44298920981))), other OSes and review/merge of [draft PR #17](https://github.com/NovrusShehaj/2D-3D-GameEngine/pull/17).

### Phase 24 — Advanced rendering and audio

- **Objective:** visual and audio fidelity for dense scenes. **Priority:** P3. **Class:** advanced.
- **Scope:** clustered-forward or deferred lighting for many lights; screen-space reflections and reflection probes; ambient occlusion; volumetric fog; time-of-day and weather; occlusion culling; environmental audio (reverb zones, occlusion). Re-evaluate the graphics-API decision (§5.5) here: OpenGL 3.3 limits (no compute, no multi-draw-indirect) may justify raising the baseline or adding a backend.
- **Dependencies:** P15, P22.
- **Verification:** image tests; GPU-time budgets per feature on the reference machine.
- **Delivery:** one published branch and PR per feature group (`p24a-lighting`, `p24b-reflections-ao`, `p24c-atmosphere`, `p24d-audio-env`).
- **Risk/effort:** Very Large.

#### P24 execution audit (2026-11-18): code PRESENT; PARTIALLY COMPLETE

- [x] CPU-clustered forward GL 3.3, SSR/probes/SSAO, volumetric fog, time/weather, conservative occlusion, per-pass timers and environmental audio are implemented. Unit/image references and tests exist; fresh Release advanced image tests and focused ASan/TSan valid-input checks run in the audit.
- [x] ADR 0011 re-evaluates the graphics API and keeps GL 3.3 with CPU/binning and fragment-pass substitutions; document is present but uncommitted.
- [ ] **AUD-03:** invalid positive-infinite FOV reaches NaN-to-int UB; the independent `undefined,float-cast-overflow` probe fails. Add validation/regression rather than infer safety from valid-scene images.
- [ ] ADR 0011's per-feature GPU/CPU budgets are explicitly proposed after measurement, **not owner-agreed gates**. Gate A/B frame budgets and Gate C agent/frame targets remain separate.
- [ ] Final current compiler/OS/hosted matrix, published branch/PR, prerequisite acceptance and review/merge remain open; combined local branch recorded in P23.

#### P24 completion record (2026-11-18, after the audit): local implementation/acceptance COMPLETE; overall PARTIALLY COMPLETE

- [x] **AUD-03 fixed** (`c9c4cf9`). `ValidateCamera` checks for finite and range-valid values in `BuildLightClusters`, `ClusterOf` and `Renderer3D::Render`; values are clamped as floats before integer conversion. 13 invalid-camera tests; the audit's `undefined,float-cast-overflow` probe passes.
- [x] Image and unit references pass in the final matrix. `RenderFeatureBench` at 1280x720: clustered 512+4 lights −3.08 ms vs uniform 8+4; SSAO +4.12, SSR +2.47, probes +1.18, fog +4.49 ms GPU; binning 0.85 ms and occlusion 2.02 ms CPU. These are within ADR 0011's **proposed** budgets after a cool-down; a thermally throttled run exceeds the two CPU proposals, and both logs are kept.
- [x] Graphics-API re-evaluation recorded (ADR 0011: stay on GL 3.3). Streamed mesh/model construction no longer syncs with the driver.
- [ ] Owner approval of per-feature budgets (C7), hosted/OS/driver coverage and review/merge of [draft PR #17](https://github.com/NovrusShehaj/2D-3D-GameEngine/pull/17).

### Phase 25 — Sandbox prototype and Release Gate C

- **Objective:** prove T4. **Priority:** P3. **Class:** advanced.
- **Scope:** `samples/OpenWorld`: streamed terrain with a small town, drivable vehicle, on-foot character, traffic and pedestrians, day/night; soak and performance validation; documentation.
- **Dependencies:** P20, P22–P24.
- **Verification / acceptance:** Gate C checklist in §12.3.
- **Delivery:** branch `feat/production-readiness-p25-sandbox-gate-c`, published, one PR.
- **Risk/effort:** Very Large.

#### P25 execution audit (2026-11-18): prototype PRESENT; PARTIALLY COMPLETE; Gate C NOT PASSED

- [x] OpenWorldCore/real-GL OpenWorld prototype contains streamed terrain/town, a drivable vehicle/on-foot animated character, traffic/pedestrians, day/night/weather, lighting/audio, UI/controls and telemetry. Cook/package tools and CI definitions exist.
- [x] Fresh Release traversal and the 8-case ASan/TSan subset pass for the built snapshot, including second entry with zero recoveries and async progress. Ongoing parked-car/route/body-accounting edits after that build are not covered by those results.
- [ ] **AUD-02:** timer/ceiling omit navigation publication and payloads; current assertions cannot prove the complete sandbox meets 2 ms / 128 MiB. Deterministic settle mode deliberately lifts wall-clock admission and is not a hitch-budget pass.
- [ ] **AUD-04:** retained real 2h run has only one lap, driving/loading nearly stop after that lap, and RSS is header-only. It exits cleanly, but does not prove repeated current multi-hour cross-map traversal or comparable leak-free loops; source identity differs from later fixes.
- [ ] Repeat stable final-head full compiler/sanitizer/whole-suite TSan checks and strict complete-workload capture; verify current source/install/sample packages and 82 public-header candidates. Earlier 72-header proof is historical.
- [ ] Publish/review the unfinished combined branch when authorized; meet Gate C C1–C7 (including inherited A/B, agreed agent/frame targets and supported OS). No Gate C, merge, tag or production-ready claim.

#### P25 completion record (2026-11-18, after the audit): local implementation/acceptance complete except Gate C; overall PARTIALLY COMPLETE; Gate C NOT PASSED

- [x] **AUD-02 fixed** (`c9c4cf9`). Whole-sandbox streaming time and payload accounting, including navigation. Hitch causes were found and fixed: driver syncs during streamed uploads (`e4dc841`), Mesa glthread off by default (`13cdea6`), and the budget rule that separates work from OS preemption (`f7ed054`). Job workers use `SCHED_BATCH` (`50d29c9`).
- [x] Strict real-GL walking-and-driving lap at `50d29c9`: **PASS**, peak 1.32 ms wall / 0.98 ms CPU, 0 preempted overruns, 38.9 MB peak payload. Final-head strict loop: **PASS**, three laps in 62 min at `2214e05`: peak 1.70 ms CPU and 0 frames over 2 ms of CPU; 7 preempted-only overruns (≤3.90 ms wall, no voluntary blocking; a pure wall-clock reading would fail). A comparison lap with `mesa_glthread=true` fails (2.09 ms CPU) and is kept.
- [x] **AUD-04 addressed:** two-hour real-time soak with 5 complete laps, fingerprinted at both ends, 0 recoveries, clean exit, flat per-lap resources and per-minute memory lines. Heap in-use bytes stay flat across laps, both in the headless probe and in the final-head real-GL loop. RSS grows about 1 MB per lap in the same steps as allocator-reserved bytes (retention, not live objects); it was flat for the soak's last 24 minutes. A plateau beyond two hours is not shown.
- [x] **AUD-05 addressed locally:** final matrix 327/327 with 0 warnings. At the final head: OpenWorld rebuilt in every configuration, Release suite, OpenWorld sample package, install with 82 standalone headers and a relocated consumer, source candidate (full suite), format, actionlint, generated content, tutorials, shipping ImGui isolation and secret scans.
- [x] Visual evidence recorded at the final head (demo recording, contact sheets, P24 references). Docs: sandbox guide, performance, release notes, ADRs 0010/0011, CHANGELOG.
- [x] Published as [draft PR #17](https://github.com/NovrusShehaj/2D-3D-GameEngine/pull/17) (draft, stacked on #16). Hosted [run 83](https://github.com/NovrusShehaj/2D-3D-GameEngine/actions/runs/44298920981) on `4768206`: all 15 executable jobs refused by Actions billing before any step ran (0 steps; the dispatch-only soak job skipped); no hosted pass is claimed ([raw](evidence/p23-p25/hosted-ci-run-83.json)).
- [ ] Gate C C1, C5, C7 (and C6 qualification: Met locally (RSS qualification)). Supported OS, review/merge. No tag.

### 10.4 Effort and risk summary

| Phase | Priority | Class | Relative effort | Principal risk |
| --- | --- | --- | --- | --- |
| P00 Baseline | P0 | Critical | Small | Re-verification surprises |
| P01 CI | P0 | Critical | Small–Medium | Billing/runner decision |
| P02 Licensing | P0 | Critical | Small | Owner decisions |
| P03 Diagnostics | P1 | Critical | Small–Medium | — |
| P04 Frame loop | P1 | Critical | Small | Input timing regressions |
| P05 Platform | P1 | Critical | Medium–Large | Breaking API |
| P06 Render core | P1 | Enabling | Medium | Software-render test flakiness |
| P07 Assets | P1 | Enabling | Medium | Untrusted file parsing |
| P08 Render2D | P1 | Enabling | Large | PR size |
| P09 Scene | P1 | Enabling | Medium–Large | Over-engineering |
| P10 Physics2D | P1 | Enabling | Large | Feel tuning |
| P11 Audio | P1 | Enabling | Medium | Threading |
| P12 Gameplay2D | P1 | Enabling | Large | Scope creep |
| P13 Gate A | P1 | Critical | Large | Late integration faults |
| P14 Render3D | P2 | Enabling | Very Large | Scope |
| P15 Lighting | P2 | Enabling | Large | Visual correctness |
| P16 Physics3D | P2 | Enabling | Large | Third-party integration |
| P17 Animation | P2 | Enabling | Large | Import edge cases |
| P18 Gate B | P2 | Critical | Large | Integration |
| P19 Dev tools | P2 | Enabling | Medium–Large | Shipping-build isolation |
| P20 Jobs/async | P3 | Advanced | Large | Data races |
| P21 Scripting | P3 | Optional | Large | Unjustified complexity |
| P22 Large world | P3 | Advanced | Very Large | Memory/hitch budgets |
| P23 Vehicles/AI | P3 | Advanced | Very Large | Tuning, scale |
| P24 Adv. rendering | P3 | Advanced | Very Large | API baseline limits |
| P25 Gate C | P3 | Advanced | Very Large | Everything above |

No calendar estimates are given: team size and weekly capacity are unknown (Q7).

---

## 11. Git Branching and Pull Request Strategy

**Original read-only audit note:** no branch was created by the audit itself. Subsequent execution/publication is tracked above; proposed names below include explicit owner overrides.

### 11.1 One dedicated branch per phase

Every phase (or approved sub-phase) is developed on its own branch, published to `origin`, and merged through its own pull request into `main`. Unrelated phases are never combined.

### 11.2 Proposed branch names

| Phase | Branch |
| --- | --- |
| P00 | `feat/production-readiness-p00-baseline` |
| P01 | `feat/production-readiness-p01-ci` |
| P02 | `feat/production-readiness-p02-licensing` |
| P03 | `feat/production-readiness-p03-core-diagnostics` |
| P04 | `feat/production-readiness-p04-frame-loop` |
| P05 | `feat/production-readiness-p05-platform` |
| P06 | `feat/production-readiness-p06-render-core` |
| P07 | `feat/production-readiness-p07-assets` |
| P08 | `feat/production-readiness-p08-render2d` |
| P09 | `feat/production-readiness-p09-scene` |
| P10 | `feat/production-readiness-p10-p11-physics-audio` (owner combined-branch override) |
| P11 | `feat/production-readiness-p10-p11-physics-audio` (owner combined-branch override) |
| P12 | `feat/production-readiness-p12-p13-gameplay-slice` (owner combined-branch override) |
| P13 | `feat/production-readiness-p12-p13-gameplay-slice` (owner combined-branch override) |
| P14 | `feat/production-readiness-p14-p15-render3d-lighting` (owner combined-branch override) |
| P15 | `feat/production-readiness-p14-p15-render3d-lighting` (owner combined-branch override) |
| P16 | `feat/production-readiness-p16-p17-physics-animation` (owner combined-branch override) |
| P17 | `feat/production-readiness-p16-p17-physics-animation` (owner combined-branch override) |
| P18 | `feat/production-readiness-p18-p19-slice3d-devtools` (owner combined-branch override) |
| P19 | `feat/production-readiness-p18-p19-slice3d-devtools` (owner combined-branch override) |
| P20 | `feat/production-readiness-p20-p22-jobs-scripting-streaming` (owner combined-branch override) |
| P21 | `feat/production-readiness-p20-p22-jobs-scripting-streaming` (owner combined-branch override) |
| P22 | `feat/production-readiness-p20-p22-jobs-scripting-streaming` (owner combined-branch override) |
| P23 | `feat/production-readiness-p23-p25-sandbox-gate-c` (owner combined-branch override; published, [draft PR #17](https://github.com/NovrusShehaj/2D-3D-GameEngine/pull/17)) |
| P24 | `feat/production-readiness-p23-p25-sandbox-gate-c` (owner combined-branch override; published, [draft PR #17](https://github.com/NovrusShehaj/2D-3D-GameEngine/pull/17)) |
| P25 | `feat/production-readiness-p23-p25-sandbox-gate-c` (owner combined-branch override; published, [draft PR #17](https://github.com/NovrusShehaj/2D-3D-GameEngine/pull/17)) |

Sub-phases append a letter and topic: `feat/production-readiness-p08a-sprites`.

### 11.3 Per-phase procedure

1. Confirm repository and remote: `git remote -v` shows `NovrusShehaj/2D-3D-GameEngine`.
2. Identify the default branch: `git symbolic-ref refs/remotes/origin/HEAD` (currently `main`).
3. Ensure a clean working tree: `git status --short` is empty. **For P00 only**, the existing uncommitted changes are the phase's input; create the branch with them in place rather than stashing or discarding.
4. Update the baseline: `git fetch origin && git switch main && git pull --ff-only` after the preceding phase's PR has merged.
5. Create the phase branch: `git switch -c <branch-name>`.
6. Implement only the approved scope of that phase.
7. Add or update tests with each change.
8. Run the validation commands for the phase (and the full suite in Debug, Release, Sanitize).
9. Update documentation, changelog, and migration notes.
10. Commit coherent, reviewable changes (formatting-only changes in separate commits).
11. Publish: `git push -u origin <branch-name>`.
12. Open a pull request against `main`.
13. Fill in the PR template (§11.4) including test evidence, limitations, and the linked roadmap phase.
14. Wait for required CI checks and code review.
15. Resolve feedback; re-run validation on the final head commit.
16. Merge only when the phase's acceptance criteria are met.
17. In the same PR, update the status table in this roadmap (or its successor tracking file) and the remaining plan.

A phase is **not complete because a PR exists**. It is complete when its acceptance criteria are met and the PR is merged (or explicitly approved under a documented alternative).

### 11.4 Pull request template

The template is committed at `.github/PULL_REQUEST_TEMPLATE.md` (added in P02). The canonical fields are:

```markdown
## Roadmap phase
P<NN> — <title> (.agents/production-readiness-master-roadmap.md §10)

## Objective and scope
<what this PR delivers; what it deliberately does not>

## Summary of implementation
## Notable architecture decisions (link ADRs)

## Testing performed
| Command | Result |
| --- | --- |

## Performance evidence (if applicable; same-runner comparison only)
## Screenshots / recordings (visual changes)

## Known limitations
## Compatibility and migration
## Rollback considerations

## Checklist
- [ ] Only this phase's scope
- [ ] Tests added/updated; Debug, Release, Sanitize green
- [ ] All required CI checks green on the head commit
- [ ] Docs and CHANGELOG updated
- [ ] Phase acceptance criteria met (list each with evidence)
- [ ] Roadmap status updated
```

### 11.5 CI and merge criteria

- Required checks (after P01): build + test on every supported compiler/OS, sanitizer job, format job, and from P06 the software-rendered image tests.
- At least one review approval. For a single-maintainer project (Q8), a documented self-review against the checklist with a 24-hour cooling period is the minimum substitute.
- Squash or merge commits are both acceptable; choose one and record it in `CONTRIBUTING.md`.
- No merge with failing, skipped, or disabled required checks. A check that cannot run is a blocker, not a pass.

### 11.6 PR size rule

Guideline: under roughly 1,500 changed lines excluding vendored code, generated files, and test fixtures. Larger phases split into lettered sub-branches, each independently green and mergeable. Vendored third-party code lands in its own commit.

### 11.7 PR dependencies and merge order

P00 → P01 → (P02 any time before a tag) → P03 → P04 → P05 → P06 → P07 → P08 → P09 → P10 → P12 → P13, with P11 merging any time after P07 and before P12. Then P14 → P15 → P16 → P17 → P18, with P19 merging after P09 and before P18. Then P20 → P22 → P23 → P24 → P25. P21 is optional.

### 11.8 Phase tracking

The status table at the top of this roadmap is the current tracking table (phase, branch, PR, state, merge commit, date); update it inside each phase PR. Never record a branch or PR that has not been verified to exist with `git ls-remote` / `gh pr view`.

---

## 12. Production Release Gates

Performance figures below are **proposed budgets, not measurements**. Each needs an owner-named reference machine (Q9) before it becomes a gate.

### 12.1 Release Gate A — Production-ready 2D foundation

**Demonstration:** `samples/Platformer2D` — two Tiled-built levels, menu and pause, checkpoints and save, enemies, collectibles, music and effects, keyboard and gamepad.

| # | Acceptance test | Pass condition |
| --- | --- | --- |
| A1 | Build matrix | Debug, Release, Sanitize green on Linux (GCC, Clang), Windows (MSVC), macOS (AppleClang) |
| A2 | Automated tests | 100% pass; zero sanitizer findings; TSan clean for audio tests |
| A3 | Rendering correctness | All 2D image tests within tolerance on the CI software renderer |
| A4 | Physics stability | All P10 regression scenes pass at 30/60/144/uncapped render rates with identical simulation output |
| A5 | Resource lifecycle | Zero live GPU objects, assets, entities, and allocator backings at exit after the scripted playthrough |
| A6 | Scene and save | Round-trip and version tests pass; interrupted-save test preserves the previous file |
| A7 | Asset robustness | Malformed-file corpus produces logged errors, no crash, no sanitizer finding |
| A8 | Scripted playthrough | Recorded-input run completes both levels deterministically in CI |
| A9 | Soak | 30-minute scripted loop: no growth in live resource counters; no crash |
| A10 | Performance (proposed) | On the named reference machine at 1920×1080: 99th-percentile frame time ≤ 16.6 ms over the playthrough, measured with the engine's frame statistics, vsync off; rationale: 60 Hz target with no visible hitches |
| A11 | Packaging | Packaged build runs from a fresh directory on each OS with no development files present |
| A12 | Diagnostics | A forced fatal error produces a log with location (and stack trace where supported) |
| A13 | Documentation | Getting-started guide and platformer tutorial executed verbatim by someone other than the author; public headers documented |
| A14 | Legal | LICENSE present; third-party notices complete; secret scan clean |
| A15 | Defects | No open P0/P1 defects against P00–P13 |

#### Gate A record (2026-11-16, P12–P13 branch) — NOT PASSED

Evidence: [`evidence/p12-p13/`](evidence/p12-p13/README.md). "Local" means Linux
x86_64 on the audit workstation (GCC 16.2.1, Clang 23.1.3, Mesa on Intel UHD 620
and llvmpipe).

| # | Status | Result |
| --- | --- | --- |
| A1 | **Not met** | Linux GCC and Clang Debug/Release/Sanitize pass locally; Windows (MSVC) and macOS (AppleClang) jobs exist but have never run. |
| A2 | Met locally | All CTest registrations pass in GCC Debug/Release/ASan+UBSan and Clang Debug/ASan+UBSan with zero sanitizer findings; audio TSan passes. Hosted CI not run. |
| A3 | Met locally, not on CI | 2D image tests (incl. new UI/particle checks) pass on hardware Mesa and llvmpipe; the hosted software-renderer job has not run. |
| A4 | Met locally | P10 regression scenes pass at 30/60/144/1000 FPS schedules; the slice's recording reproduces the same hash at 30/60/144/1000 FPS and in the real binary at uncapped rates. |
| A5 | Met locally | After the scripted playthrough: 0 live GPU objects, assets, voices, entities (level unloaded), and allocator backings, in the fake-platform test and the real binary (also under ASan). |
| A6 | Met locally | Scene round-trip/version (P09) and save round-trip/version/corruption/interrupted-write tests pass. |
| A7 | Met locally | Engine malformed corpora (images, JSON, audio, saves, bindings, recordings) pass under ASan/UBSan; the game exits with a logged cause (no crash) on truncated levels, missing/corrupt textures, corrupt music, and truncated demos, and recovers from a corrupt save and invalid bindings. |
| A8 | Met locally, not on CI | Recorded keyboard input through the fake platform completes both levels deterministically in every local configuration; CI has not executed. |
| A9 | Met locally | 30 simulated minutes through the fake platform: 34 complete playthroughs, identical live asset/voice/entity/body counts at every loop start, the recorded hash on every loop, zero leaks at exit. Real-time run of the actual binary: 30 minutes wall-clock (23:55–00:25 UTC), real window/GL on Intel Mesa, 60 fps limiter, null audio: 106,294 frames, 34 complete playthroughs looped from the title, no crash, exit 0, and 0 live assets/voices/GPU objects/memory backings at exit (`soak-30min-realtime.log`; the final hash is of the unfinished 35th run). Per-loop counters are sampled only in the simulated soak. |
| A10 | **Not met** | No measurement on the owner-named reference machine (Q9). ADR 0012 names the maintainer's Fedora 43 laptop and Windows 11 x64 machine; neither has been measured (ENG-P9-001). Local baseline only (Intel UHD 620 laptop, window size set by the tiling window manager, not exactly 1920x1080): vsync-off frame-interval p99 4.2 ms over five full playthroughs (max 25.8 ms), measured by the sample's frame-time capture. (P19 has since added `Profiler`, `Render::GpuTimer` and the DevUI performance panel.) The capture is now one command: `scripts/frame_time_report.py` runs the playthrough and writes interval p50/p95/p99, the requested and actual framebuffer size with a `resolution_matches_request` verdict, the vsync state and the OS/CPU/renderer inventory to `summary.json` ([method](../docs/performance.md#gate-a-a10-frame-time-capture)). The item stays open until that record comes from the named reference machine; the tooling is not a measurement. |
| A11 | **Partially met** | The Linux package runs from a fresh directory with no development files and reaches victory with zero leaks; Windows/macOS packages not built. |
| A12 | Met locally | A forced assertion logs file:line and a stack trace, then aborts (`forced-fatal.log`). |
| A13 | **Not met** | Getting-started guide and tutorial exist; the author ran their commands (using the documented `CMAKE_PREFIX_PATH` variant for this host's GLFW prefix); the tutorial's code is compiled and snippet-checked; public headers carry contract comments. Execution by someone other than the author is outstanding. |
| A14 | Met for the source and Linux package | MIT LICENSE, THIRD_PARTY.md, and notices ship in the package; the history secret scan (P02) must be re-run before any tag. |
| A15 | **Not met** | P05/P06 cross-platform and hosted criteria remain open; P10–P13 are unmerged. No known open functional defects in P12–P13 code. |

### 12.2 Release Gate B — Production-ready 3D foundation

**Demonstration:** `samples/Scene3D` — third-person animated character in a small lit and shadowed level with physics props, triggers, audio, UI, and save/load.

| # | Acceptance test | Pass condition |
| --- | --- | --- |
| B1 | Gate A still passes | All A-tests green on the release commit |
| B2 | 3D rendering | glTF reference scenes and shadow/post image tests within tolerance |
| B3 | 3D physics | P16 regression scenes pass at multiple render rates |
| B4 | Animation | Pose, blend, and state-machine tests pass |
| B5 | Import robustness | Malformed glTF corpus: no crash, no sanitizer finding |
| B6 | Scripted run and soak | Scripted traversal completes; 30-minute soak shows no resource growth |
| B7 | Performance (proposed) | On the named reference machine at 1920×1080: 99th-percentile frame time ≤ 16.6 ms in the sample scene; GPU and CPU frame breakdown recorded |
| B8 | Tools | Inspector edits and saves the sample scene; shipping build contains no developer-UI symbols |
| B9 | Packaging, docs, legal, defects | As A11–A15 for 3D content |

### Release Gate B record (P18–P19, 2026-11-17) — **NOT PASSED**

Evidence: [`evidence/p18-p19/`](evidence/p18-p19/README.md). "Local" means Linux
x86_64 on the audit workstation (GCC 16.2.1, Clang 23.1.3, Mesa on Intel UHD 620
and llvmpipe).

| # | Status | Result |
| --- | --- | --- |
| B1 | **Not met** | Gate A is not passed (A1, A10, A11, A13, A15 open). Every existing A-test passes locally on this tree in all eight configurations, including the platformer playthrough, real-binary replay and package verification. |
| B2 | Met locally, not on CI | P15 glTF reference and shadow/post image tests pass in all configurations and on llvmpipe. |
| B3 | Met locally, not on CI | P16 physics regression scenes pass; the slice's recording reproduces one hash at 30/60/144/1000 FPS and in Debug/Release binaries. |
| B4 | Met locally | P17 pose, blend, state-machine and image tests pass; the slice exercises idle/walk/run transitions. |
| B5 | Met locally | Malformed glTF corpora (import and animation) pass under GCC and Clang ASan+UBSan with zero findings. |
| B6 | Met locally, not on CI | Key-script traversal completes (1,136 ticks); 30-minute simulated soak (95 playthroughs, stable counters) and 30-minute real-time soak of the Release binary (57,031 frames, 95 playthroughs, zero leaks). |
| B7 | **Not met** | No owner-named reference machine (Q9). Local Intel UHD 620 baseline (WM-sized window, not 1920x1080): GPU p99 29–30 ms, CPU p99 3.4–4.0 ms, frame-interval p99 29–31 ms: over the 16.6 ms budget on this integrated GPU. CPU/GPU breakdown recorded (`perf-summary.log`, CSVs, DevUI). |
| B8 | Met locally, not on CI | `devui-scene3d-inspector`: the inspector edits and saves the Lantern Yard level and hot reload applies it; Release builds and packages contain no ImGui symbols (`check_no_imgui.py`, positive control on DevUI). |
| B9 | **Partially met** | Linux package verified from a fresh directory; Windows/macOS packages not built; docs and tutorial exist but were not run by someone other than the author; licences/notices ship; hosted CI not run; review/merge open. No known open functional defects in P18–P19 code. |

### 12.3 Release Gate C — Advanced 3D sandbox capability

**Not a prerequisite for declaring the foundation production-ready.** Pursue only if the product goals require it (Q10).

**Demonstration:** `samples/OpenWorld` — streamed terrain several kilometres across with a small town, a drivable vehicle, an on-foot character, traffic and pedestrians, and a day/night cycle.

| # | Acceptance test | Pass condition |
| --- | --- | --- |
| C1 | Gates A and B still pass | Green on the release commit |
| C2 | Streaming | Automated cross-map traversal on foot and by vehicle stays under the agreed memory ceiling with no load hitch above the agreed budget |
| C3 | Thread safety | Full suite TSan clean |
| C4 | Vehicles | Stability regression scenes pass (speed, jumps, slopes, collisions) |
| C5 | Navigation and AI | Path correctness tests pass; agreed agent count sustained at target frame time |
| C6 | Soak | Multi-hour traversal loop: no leak growth, no crash |
| C7 | Performance | Owner agreed this workstation, 128 MiB streamed CPU/GPU payloads and 2 ms main-thread streaming work/frame before P22 implementation. These are P20/P22 workload limits; Gate C full-game/vehicle/AI budgets and acceptance remain open. |

---

### Gate C audit record (2026-11-18) — **NOT PASSED**

| Item | Status | Audit result |
| --- | --- | --- |
| C1 | Not met | Gates A/B remain not passed; unmerged dependencies and platform/hosted requirements remain |
| C2 | Not met | P25 total streaming time/payload assertions omit navigation (AUD-02); old P22-only capture is not a sandbox pass |
| C3 | Unverified on final current tree | Historical P23 full TSan fails; fresh 8/8 subset passes, not 38/38 final-head coverage; no new hosted pass |
| C4 | Met locally for tested snapshot | Vehicle regression cases are implemented and pass fresh Release/ASan/TSan checks; no supported-OS claim |
| C5 | Partially met | Path/crowd/traffic tests and baselines present; nav bounds/rejection defect open and agent-count/frame-time target not agreed |
| C6 | Not met | Earlier 2h clean exit only one lap; no sampled RSS or current source identity/repeated-lap proof (AUD-04) |
| C7 | Partially met | P20/P22 workstation/128 MiB/2 ms agreement retained; P24 feature budgets and full sandbox/agent targets remain unapproved |

### Gate C record (P23–P25 completion pass, 2026-11-18) — **NOT PASSED**

Evaluated on `feat/production-readiness-p23-p25-sandbox-gate-c`, Linux x86_64 reference workstation only ([evidence](evidence/p23-p25/README.md)). Matrix, soak and first strict lap: `50d29c9`. Final code head: `2214e05`. This record updates C2–C6 of the audit record above, which is kept as reviewed.

| Item | Status | Evidence |
| --- | --- | --- |
| C1 | Not met | Gates A and B are not passed; #11–#16 are unmerged; hosted CI refused by billing ([run 83](https://github.com/NovrusShehaj/2D-3D-GameEngine/actions/runs/44298920981)) |
| C2 | Met locally for the agreed P20/P22 limits | Strict real-GL walking-and-driving lap (3.89 km on foot, 7.84 km driven) at `50d29c9`: peak payload 38.9 MB including navigation, against the 128 MiB limit; peak streaming 1.32 ms wall / 0.98 ms CPU per frame, against 2 ms; 0 preempted overruns. Final-head strict loop: **PASS**, three laps in 62 min at `2214e05`: peak 1.70 ms CPU and 0 frames over 2 ms of CPU; 7 preempted-only overruns (≤3.90 ms wall, no voluntary blocking; a pure wall-clock reading would fail). Linux on the UHD 620 only |
| C3 | Met locally | Whole-suite TSan 38/38 at `50d29c9`, without suppressions, with engine, Jolt, job, audio and decode workers enabled. Mesa runs as llvmpipe with `LP_NUM_THREADS=0`; Mesa itself is not certified. No hosted run |
| C4 | Met locally | Vehicle scenes for speed/braking, steering, jumps, a 15° slope, wall collisions and determinism pass in all nine configurations |
| C5 | Partially met | Path, crowd and traffic correctness tests pass everywhere; the LOD crowd takes 0.82 ms mean at 1000 agents. No agent count or target frame time has been agreed |
| C6 | Met locally (RSS qualification) | Two-hour real-time soak at `50d29c9`: 5 complete laps, 21,218 loads, exit 0, clean shutdown. Source, binary and archive fingerprints are identical at both ends, and per-lap resource counts match. Heap in-use bytes do not grow: the headless eight-lap probe stays at 65.08–65.18 MB, and the final-head real-GL loop reads 88.81/88.87/88.87 MB at its lap boundaries. RSS grows about 1 MB per lap in steps that match glibc's reserved-heap growth, and was flat for the soak's last 24 minutes. Not shown beyond two hours or on other platforms |
| C7 | Partially met | The agreed P20/P22 limits are met (C2). P24 per-feature budgets are measured and proposed (ADR 0011) but not approved. No full-game frame budget is agreed; the sandbox is GPU-bound at about 22 ms p99 on the UHD 620 |

## 13. Recommended Execution Order

### 13.1 Critical path to the earliest defensible release

- **Foundation release (T0):** P00 → P01 → P02 → P03 → P04 → P05.
- **First production-ready engine claim (Gate A):** the above, then P06 → P07 → P08 → P09 → P10 → P11 → P12 → P13.

### 13.2 Immediate next actions (audit order, 2026-11-18)

1. Fix AUD-01 navigation retirement/backpressure and AUD-03 invalid camera conversion with regression coverage.
2. Finish ongoing P25 car/route/body ownership changes, then fix AUD-02 total streaming timing/residency accounting; do not hide recoveries, overruns or retained jobs.
3. Identify/freeze a final tree and execute the full Debug/Release/ASan/TSan matrix, software-renderer checks and strict complete-workload capture. Disposition the external compiler warning. Current audit passes are snapshot-specific/subsets, not final all-green certification.
4. Rerun P25's actual multi-hour repeated-lap driving/walking soak with consistent per-lap counters, populated memory telemetry and matching source/binary fingerprints; verify current 82-header/source/install/sample packages.
5. Complete/track the existing docs/evidence and publish/review the P23–P25 branch when authorized. This audit only edits the roadmap/audit evidence and preserves existing implementation work.
6. Resolve Q2 (hosted runner/billing and branch protection), run Windows/macOS/manual/audio/controller/package checks, agree remaining reference/agent targets and have an independent person execute the tutorial.
7. Review/merge dependencies in order (#11 → #14 → #12 → #13 → #15 → #16, then the P23–P25 delivery) and pass Gates A/B/C before their release/tag claims. Do not substitute more features or older green logs for unfinished acceptance.

**Progress (P23–P25 completion pass, 2026-11-18):**
- Items 1–4 are done locally: AUD-01/02/03 fixes; car, route and body ownership finished; final-snapshot matrix; strict whole-sandbox runs; a five-lap fingerprinted soak; and 82-header, source, install and sample packages.
- Item 5 is done: docs and evidence are committed, and the branch is published as [draft PR #17](https://github.com/NovrusShehaj/2D-3D-GameEngine/pull/17).
- Items 6 and 7 remain open. They are owner and external actions: hosted CI billing and branch protection, other OSes, agreed targets, independent tutorial execution, review and merge.

### 13.3 Parallelizable and blocked work

| Work | Can run in parallel with | Blocked by |
| --- | --- | --- |
| P02 Licensing | P00, P01 | Owner decisions |
| P11 Audio | P08, P09, P10 | P07 |
| P19 Dev tools (overlay) | P09–P12 | P08 |
| P17 Animation | P15, P16 | P14 |
| P01 CI | — | Billing/runner (external) |
| Any tagged release | — | P02 |
| P20 onwards | — | Gate B and evidence of need |

### 13.4 Early vertical slices

Do not wait for P13 to integrate. Keep `samples/Sandbox` growing as a living slice:

- After P06: textured quad.
- After P08: scrolling tilemap with a sprite.
- After P10: a controllable character on that tilemap (this is the first real test of loop + input + render + physics together; expect to revise P04/P09 interfaces here).
- After P11–P12: sound, menu, save.

P13 then polishes rather than integrates. Apply the same approach to 3D from P14.

### 13.5 Release milestones

| Milestone | Content | Suggested version |
| --- | --- | --- |
| M0 | P00–P02 merged: committed, licensed foundation (P02); CI protection still pending P01/Q2 | 0.1.0 (first tag) |
| M1 | P03–P05: portable foundation (T0); P05 cross-platform verification pending | 0.2.0 |
| M2 | P06–P08 code merged (including P08); P06 CI acceptance and platform release proof remain open | 0.3.0 |
| M3 | Gate A | 0.5.0 or 1.0.0 (owner decision) |
| M4 | Gate B | next major/minor |
| M5 | Gate C | later major |

---

## 14. Definition of Done

### 14.1 Phase-level

The checklist applies to the relevant final snapshot. A qualified local/historical completion or a specifically recorded owner waiver is not a generic waiver for other phases or release gates. A merged PR alone does not prove every item; code presence, local proof and delivery status are recorded separately in the current ledger.

- [ ] Every scoped task implemented; excluded items untouched.
- [ ] Tests added for new behaviour and for each failure path.
- [ ] Debug, Release, and Sanitize suites green locally and in CI on the final head commit.
- [ ] Each acceptance criterion has linked evidence in the PR.
- [ ] Documentation, changelog, and migration notes updated.
- [ ] No new warnings under the project warning set on any supported compiler.
- [ ] Branch published; PR reviewed and merged.
- [ ] Roadmap status updated in the same PR.

### 14.2 Subsystem-level

A subsystem is done when: its public API is documented with ownership, threading, and error contracts; it has unit tests and at least one integration test with a neighbouring subsystem; malformed inputs (where it parses data) are covered by a sanitizer-run corpus; its resources are counted and verified zero at shutdown; it is used by at least one sample; and it has no open P0/P1 defects.

### 14.3 Foundational production readiness

- **2D:** Gate A (§12.1) passes in full on a tagged commit.
- **3D:** Gate B (§12.2) passes in full on a tagged commit.

The engine may be called "production-ready for 2D" only after Gate A and "production-ready for 3D" only after Gate B. Until then the README maturity statement stays as honest as it is today.

### 14.4 Advanced capability

Gate C (§12.3) passes on a tagged commit, with budgets agreed before P22 starts.

---

## 15. Open Questions and Unverified Assumptions

### 15.1 Decisions requiring project-owner input

| # | Question | Needed by | Default if unanswered |
| --- | --- | --- | --- |
| Q1 | Should planning documents live in `.cursor/` (where they are) or `.agents/` (where this file was requested)? | P00 | **Resolved in P00:** leave originals in `.cursor/`; keep this roadmap in `.agents/`; cross-link both in README |
| Q2 | Fix GitHub Actions billing, make the repository public for free minutes, or use another runner? | P01 | **Deferred by owner:** the workflow/toolchain is merged, but hosted CI and branch protection remain pending. This is still a release blocker. |
| Q3 | Dependency policy: vendoring, pinned `FetchContent`, or a package manager? | P02 | **Resolved in P02:** system packages for platform dependencies; vendored small libraries; `FetchContent` pinned to a full commit hash for larger libraries; no floating versions. |
| Q4 | Target platforms: Linux only, or Linux + Windows + macOS? Any consoles or mobile? | P05 | Linux, Windows, macOS desktop |
| Q5 | Which licence? (The old README said MIT; nothing was ever granted.) | P02 | **Resolved in P02:** MIT License, copyright (c) 2026 Novrus Shehaj. |
| Q6 | Is a scripting language wanted? | P21 | **Resolved 2026-11-17:** implement Lua and record actual iteration-time evidence (ADR 0009/P21). |
| Q7 | Team size and weekly capacity? | Scheduling | No calendar estimates |
| Q8 | Is there a second reviewer for PRs? | P01 | Documented self-review with cooling period |
| Q9 | Reference machine(s) for performance budgets? | P13/P22 | **P20/P22 resolved 2026-11-17:** this i7-8665U/UHD 620 Linux workstation, 128 MiB streamed payloads and 2 ms main-thread streaming work/frame. Gate A/B frame-time decisions remain open; this does not pass their budgets. ADR 0011 proposes P24 feature budgets without owner approval; Gate C agent-count/frame-time targets remain undecided. The P23–P25 completion pass measured against this workstation (see the Gate C record); it did not set new targets. It applies the 2 ms limit as streaming **work** (thread CPU, plus any voluntary blocking). OS-preemption-only wall-clock overruns are reported but pass; the final-head loop had 7, the worst at 3.90 ms. The owner should confirm this reading. |
| Q10 | Is Gate C a product requirement or an aspiration? | After Gate A | P22 approval is recorded. P23–P25 implementation now exists on the local combined branch; working-tree ADRs 0010/0011 record its combined-branch decision. This is not Gate C product/performance/release acceptance; targets and delivery remain open. Update 2026-11-18: ADRs 0010/0011 are committed, and the branch is published as [draft PR #17](https://github.com/NovrusShehaj/2D-3D-GameEngine/pull/17). The question itself remains open. |
| Q11 | Is the engine intended for the owner's own games, for outside developers, or as a learning project? | P02 | Outside-usable open-source engine |

### 15.2 Missing information and validation needed

| Item | What is needed |
| --- | --- |
| 27 input/application tests | **Verified in P00:** all 61 original cases pass in Debug/Release/ASan+UBSan with GCC and with Clang. **P03:** 68 cases plus the assertion-death wrapper pass in five configurations. **P04:** 74 cases plus the assertion-death and real-GLFW lifecycle tests pass in five configurations. **P06:** `render-core` triangle/quad image tests pass on llvmpipe and hardware Mesa. **P07:** 80 engine cases include asset tests; PNG/JPEG render and truncated/random image fuzzing pass on llvmpipe. Logs in `.agents/evidence/p04/`, `.agents/evidence/p06/`, and `.agents/evidence/p07/`. |
| Install/consumer, source archive, benchmark | **Verified in P00/P03:** relocated consumer exits 0; archive builds and tests; benchmark runs; installed-header seam check passes. |
| Diagnostics and installed-header seams | **Verified in P03:** `Core/Log` sink/filter/assertion tests pass, the assertion death path is exercised, and installed headers contain no test symbols. |
| Real-window behaviour (resize, DPI, minimize, fullscreen, focus) | P05 event/scale plumbing is implemented; the manual checklist on Windows/macOS (and Linux target hardware) has not executed. |
| Windows/macOS compile and unit tests | P05 CI job definitions exist; no runner has executed them. |
| Controller hotplug | Physical controller test (P05/P13) |
| CPU use when minimized (D3) | **P04 fixed the busy-spin** with `glfwWaitEventsTimeout`; the fake-platform test asserts the wait path and no updates while idle. CPU percentage was not profiled. |
| Addendum results | **Regenerated in P00:** logs are in `.agents/evidence/p00/`. |
| Hosted CI execution, required checks, artifact download | P01 workflow/toolchain is merged; hosted execution and branch protection are deferred by owner (Q2). Release blocker. |
| Whether `origin` still has `dev/production-readiness` | `git ls-remote origin` (not run; no ref was fetched locally) |
| Secret-content clearance | **Resolved in P02:** gitleaks 8.30.1, all commits reachable from all refs, 0 findings; see `docs/security-scan.md`. Re-run before every tag. |

### 15.3 Assumptions made by this roadmap

- OpenGL 3.3 core remains the single graphics backend through Gate B.
- Third-party libraries with permissive licences are acceptable (subject to Q3, Q5).
- The existing foundation modules are kept, not rewritten.
- Library choices named in §5.5 (glad, stb, miniaudio, cgltf, Jolt, Dear ImGui, Recast/Detour, optional Box2D/EnTT) are recommendations to be confirmed by an ADR in the phase that introduces each; versions and licences must be re-checked at that time.

---

## 16. Final Recommendations

### Highest-value improvements

1. **Commit the verified work (P00).** **Completed:** the verified baseline is on `main` with retained evidence.
2. **Get CI running (P01).** The workflow/toolchain is merged, but hosted execution and branch protection are deferred by owner decision. The local matrices are interim evidence; resolve Q2 before any release.
3. **Add a licence (P02).** **Completed:** MIT `LICENSE`, attribution policy, and a clean history scan.
4. **Fix portability before building a renderer (P05 before P06).** The cheapest moment to wrap GLFW and add a GL loader is while the only draw call is `glClear`.
5. **Build 2D first and keep a living vertical slice (§13.4).** It validates every shared system at a fraction of the 3D cost.
6. **Integrate proven libraries for physics, audio, and import.** Spend original engineering on the renderer, the gameplay layer, and tools.

### Most urgent technical risks

- R1 uncommitted work (resolved in P00), R2 hosted CI deferred (P01 workflow merged, no runs), R3 no licence (resolved in P02). Hosted CI remains the critical external blocker.
- R4 expectation gap — keep every public claim tied to a passed gate.
- R6/R7 portability and API leakage — cost grows with every line written on top.

### Recommended first implementation phase

**Finish validation/hardening of the existing P23–P25 prototype and its open audit findings.** P00–P09 are merged into main; P10–P22 remain in open PRs; P23–P25 is local/unpublished with ongoing edits. The next task is to close AUD-01–06 and the original release gates, not claim that code presence or old snapshot logs establish 100% completion. The current ledger/audit record replaces the old recommendation to begin P09 or describe later capabilities as absent. *Update after the P23–P25 completion pass:* AUD-01–05 are fixed or addressed locally and the branch is published. The next actions are owner and external: hosted CI, agreed Gate C targets, other OSes, review and merge.

### Rationale for the sequence

The roadmap moves from *trust* (committed, tested, licensed) to *spine* (diagnostics, fixed step, portable platform) to *capability* (render → assets → 2D → scene → physics → audio → gameplay) to *proof* (Gate A), then repeats capability-and-proof for 3D, and only then considers large-world systems. Each step is the cheapest point at which to do that work and produces something demonstrable. Foundational defects are never deferred behind features, and advanced ambitions are never allowed to masquerade as foundation requirements.

P20–P22 execution update (2026-11-17): implementation is now published in draft PR #16 on the dedicated combined branch. P20–P22 implementation/local acceptance is complete, including the real two-hour and ASan hour soaks, as recorded above. Prerequisite release gates, hosted CI and review are still open. The implementation request does not authorize merging or tagging ahead of those gates.

Hosted P20–P22 [run 81](https://github.com/NovrusShehaj/2D-3D-GameEngine/actions/runs/44046869193), implementation commit `4ed8d67`: all fourteen executable workflow jobs refused before starting due to account billing/spending limits; no steps/logs, no hosted engine-test pass. The dispatch-only two-hour job is skipped on PR events. Raw API annotations are retained in P20–P22 evidence.

Implementation audit update (2026-11-18): current capability tables and 26-phase ledger now distinguish historical accepted scope, current code, local evidence, delivery and release acceptance. P23–P25 execution records and Gate C audit are added. Existing implementation files were not changed by this audit; concurrent later changes are inventoried in its evidence.

P23–P25 completion update (2026-11-18, after the audit): the audit's code findings are fixed with regressions. Final-snapshot acceptance evidence exists for the agreed P20/P22 limits on this workstation: matrix, strict budget runs, multi-lap soak and packages. The branch is published as [draft PR #17](https://github.com/NovrusShehaj/2D-3D-GameEngine/pull/17), stacked on #16. Hosted [run 83](https://github.com/NovrusShehaj/2D-3D-GameEngine/actions/runs/44298920981) on `4768206`: all 15 executable jobs refused by Actions billing before any step ran (0 steps; the dispatch-only soak job skipped); no hosted pass is claimed ([raw](evidence/p23-p25/hosted-ci-run-83.json)). P23–P25 remain **PARTIALLY COMPLETE** overall, and Gate C is **NOT PASSED** (C1, C5, C7). No tag or production-ready claim is made.
