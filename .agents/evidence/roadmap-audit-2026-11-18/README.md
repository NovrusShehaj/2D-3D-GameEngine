# Implementation, acceptance and delivery audit — 2026-11-18

Audited repository: `NovrusShehaj/2D-3D-GameEngine`. Starting local head:
`8155f1587f823b5e27264ec52e42781e11e3bb3c`, branch
`feat/production-readiness-p23-p25-sandbox-gate-c`, with existing uncommitted
code/docs/evidence. [Starting inventory](starting-state.json) records the exact
state and 623 source/document hashes. The working tree changed during the audit;
[concurrent-changes.json](concurrent-changes.json) identifies later edits. Test
results cover the built snapshot, not every subsequent edit. This audit changes
the roadmap and adds audit evidence only; it does not fix implementation code,
commit someone else's work, publish a branch, merge a PR or create a tag.

## Conclusion and completion rules

The code is far beyond the roadmap's stale "no physics, 3D, audio, animation,
UI or scripting" description. P00–P22 have implementation and substantial
historical local evidence. P23–P25 also have real implementations and tests;
they are not absent, but they cannot be certified complete.

- **Accepted historical scope completions:** P00, P02, P03 and P04. Preserve the
  recorded pre-CI/local-evidence alternatives and owner waivers. These qualified
  historical completions do not certify every later change or pass release CI.
- **P07–P09:** original local scopes complete and merged; the unwaived global
  definition of done still requires hosted/platform acceptance. Label local and
  overall status separately, rather than turn "local complete" into "100%".
- **P05–P22 overall:** partial wherever acceptance, prerequisites, CI, review or
  merge remain open. P13 and P18 include release gates that have not passed.
- **P23–P25:** code present, partially complete; confirmed defects and incomplete
  acceptance/delivery evidence below. No full final-head matrix or current
  multi-lap soak is established.
- **Release Gates A, B and C:** NOT PASSED. No unqualified "100% production
  ready" or "all §14 items satisfied" claim is supported. Do not manufacture a
  completion percentage from file counts or passing tests.

Historical completion records are not revoked; their date, scope and approved
exceptions remain visible. The current audit/ledger takes precedence over stale
capability descriptions and statements that implied later work was still absent.

## Findings, ordered by impact

### AUD-01 — P1: navigation cancellation bypasses the pending-work bound

[`TileStreamer.cpp:13–24,33–43`](../../../src/Engine/Navigation/TileStreamer.cpp#L13)
erases a pending future when a request is replaced/removed, but the queued/running
job is neither cancelled nor retained in admission accounting. Its immutable
geometry and result remain owned by the job. `maxPending` therefore bounds map
entries, not outstanding work or retained source geometry. The global JobSystem
queue is still bounded; this is a bypass of the streamer's bound, not an infinite
queue or a use-after-free claim.

The [audit probe](navigation-cancellation-probe.cpp) blocks one worker, configures
`maxPending=1`, then requests/removes 32 tiles. [Result](navigation-cancellation-probe.log):
**32 queued navigation jobs, 33 geometry owners, reported pending=0**.
Additionally, [`SandboxGame.cpp:231`](../../../samples/OpenWorld/SandboxGame.cpp#L231)
ignores Request's false return, while PumpStreaming checks `failed`, not rejected
submissions: pressure can leave a resident cell without its navigation request.

Required: account retired/running builds until completion, make cancellation
cooperative or bounded, preserve backpressure, handle/retry rejected requests,
and add a cancellation-churn/geometry-residency regression. Applies to P23/P25.

### AUD-02 — P1: sandbox budget assertions omit navigation work and payloads

[`SandboxGame.cpp:278–302`](../../../samples/OpenWorld/SandboxGame.cpp#L278)
records WorldStreamer::Update's time and resident/reserved bytes. Navigation
publication (`navStream->Pump`) happens afterward; its time is excluded.
Deterministic settling repeatedly updates/waits and retains only the last
WorldStreamer timer, rather than total streaming work. The CLI's
[`--verify-budgets` checks](../../../samples/OpenWorld/main.cpp#L218) use those
partial fields.

The backend's [byte estimate](../../../samples/OpenWorld/SandboxGame.cpp#L233)
counts mesh/heightfield/body estimates, but excludes generated/published nav tiles
and retained navigation-build inputs. NavMesh already exposes GetTileBytes and
[copies tile bytes on publication](../../../src/Engine/Navigation/NavMesh.cpp#L303),
yet those bytes are not included in the sandbox ceiling. This does not prove the
observed run exceeded 128 MiB; it means its assertion is not proof that all streamed
payloads fit the declared ceiling.

Required: measure total main-thread streaming publication/settling and account
navigation residency/in-flight reservations in the agreed payload budget (keeping
metadata/driver/RSS exclusions explicit). Then rerun a strict full walking/driving
Release capture. Earlier P22-only captures do not establish Gate C C2.

### AUD-03 — P2: invalid camera FOV reaches undefined numeric conversion

[`BuildLightClusters` validation](../../../src/Engine/Render3D/LightClusters.cpp#L58)
checks FOV positivity but accepts positive infinity. Projection produces NaN;
[`tile()` casts it to int](../../../src/Engine/Render3D/LightClusters.cpp#L121).
The [minimal probe](cluster-camera-probe.cpp), compiled with
`-fsanitize=undefined,float-cast-overflow`, [exits 1](cluster-camera-probe.log)
with **"-nan is outside the range of representable values of type 'int'"**.
This extra float-cast instrumentation is stated explicitly; ordinary passing
valid-input tests do not cover this error path.

Required: reject non-finite/invalid camera inputs and guard conversion ranges;
add negative camera tests for the public clustered-light API. Applies to P24.
Implementation files were left unchanged.

### AUD-04 — P1 acceptance gap: the P25 two-hour log is not a multi-lap proof

The original `p23-p25/soak-2h-realtime.log` records a real two-hour run and clean
shutdown (01:30:36–03:30:37 UTC), but **only one lap**. At lap 1 it reports 3,641
loads / 7,815 m driven; at exit 3,643 loads / 7,815.3 m driven. It does not establish
continued walking-and-driving cross-map streaming or comparable repeated-lap
resource counts for the remaining duration. `soak-rss.log` contains only a header,
so it provides no RSS growth samples. During this audit, external work moved
these three files under `p23-p25/diagnostic/soak-2h-first-attempt-*`; the
[audit copies and source hashes](historical-p25-evidence-copies.json) retain this
reviewed evidence, including the [soak log](historical-p25-soak-2h.log).

The retained fingerprint does not match later SandboxGame/main/WorldStreaming
changes; WorldLayout also changed during this audit. That older run is useful
clean-exit evidence for its snapshot, not current Gate C C6 acceptance. Current
parked-car/recovery/route/counter work must not inherit its soak status.

Required: finish a stable snapshot, rerun the actual multi-hour loop, require at
least two complete driving/walking laps, retain per-lap resource counters and
populated memory telemetry, and check source/binary fingerprints at both ends.
Do not relabel a clean exit or one lap as complete multi-hour traversal acceptance.

### AUD-05 — acceptance/delivery gap: no final all-green snapshot

The retained P23–P25 matrix reports five unsanitized configurations passing
35/35 or 38/38, three sanitizer configurations failing traversal, and the full
TSan run failing 15/38 (many driver reports plus traversal starvation). A later
forward-progress fix exists in the working tree. This audit's eight focused
ASan/UBSan and eight focused TSan checks pass on the built snapshot, including
second entry, zero recoveries and async progress; they do not turn the old full
TSan result into a new 38/38 pass.

The refreshed Release run passes 34/35 and times out `tutorial-3d-smoke` at the
unchanged 60-second limit. The same software-driver case also times out alone
while sanitizer work is active; the normal Intel-driver case passes in 1.35 s.
After sanitizer load ended, the same software-isolated case passed in **55.95 s**.
The audit used `LP_NUM_THREADS=0` for that Release comparison as well as TSan;
normal Release CI does not set it. Retain that environment distinction and the
raw failed logs; do not claim a proven engine/CI regression from these timeouts.
With the software renderer and default Mesa worker settings (LP_NUM_THREADS unset),
the isolated retry passes in **16.97 s**. [Raw comparison](release-tutorial-default-mesa.log).

Source continued changing during the audit. Final-head Debug/Release/sanitizer
and full TSan evidence, packaging and strict budget acceptance therefore still
need a stable snapshot. The P23–P25 branch is local only; ADRs/docs/evidence are
partly untracked and there is no PR for it.

### AUD-06 — other completion qualifiers

- The Clang retained builds contain a Recast/Detour `-Wnontrivial-memcall`
  warning (`DetourNavMesh.cpp:243`). Authored sources use `-Werror`; this external
  source warning is not thereby absent. A later external edit during this audit
  adds a scoped `-Wno-nontrivial-memcall` option to `recast_nav` in
  `cmake/RecastDependency.cmake`; it was not in the tested snapshot. Its review
  and final compiler validation remain open; retain the original diagnostics.
- ADR 0011 labels its per-feature GPU budgets **proposed, not owner-agreed**.
  Gate C's agent-count/frame-time targets remain undecided. P20/P22's 128 MiB /
  2 ms agreement does not silently approve P24 budgets or Gate A/B frame times.
- GitHub confirms PRs #1–#10 merged; #11–#16 open (#12/#13/#15/#16 draft).
  Remote main is `71e9c2f`, through P09, and **unprotected**. No P23–P25 remote
  branch exists. Latest published run 82 remains failed; retained annotations
  show billing refusal before steps. No new hosted pass is established.
- Missing P23–P25 package/install/source-candidate evidence is **unverified**, not
  proof the tooling is absent. There are 82 current installed-header candidates;
  P20's 72-header package proof does not automatically cover the additions.

## Phase-by-phase ledger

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
| P23 | Wheeled vehicles, Recast/Detour/crowd, behaviour trees/traffic LOD and foot IK | Code and tests present; navigation pending-work/backpressure defect AUD-01 | Local P23–P25 branch; no remote branch or PR; docs/evidence partly untracked | PARTIALLY COMPLETE |
| P24 | CPU clustered GL 3.3, SSAO/SSR/probes/fog/weather/occlusion and environmental audio | Code/reference tests present; invalid-camera UB AUD-03; per-feature budgets unapproved | Local P23–P25 branch; no remote branch or PR | PARTIALLY COMPLETE |
| P25 | 4 km OpenWorld town, drivable vehicle/on-foot character, traffic/pedestrians/day-night | Prototype and checks present; budget/soak/final-snapshot evidence gaps AUD-02/AUD-04/AUD-05; Gate C NOT PASSED | Local P23–P25 branch; no remote branch or PR; ongoing uncommitted edits | PARTIALLY COMPLETE |

## Verification performed and scope

[Historical log inventory](historical-evidence-inventory.json),
[manifest checks](manifest-review.json), [delivery checks](delivery-review.json),
[main protection](main-protection.json), and fresh build/CTest command receipts
and the [verification summary](verification-summary.json) identify evidence separately
from claims. [Probe reproduction commands](reproduce-probes.md) accompany their
source/logs. The [final snapshot](final-state.json) records later source hashes;
[SHA256SUMS](SHA256SUMS) covers the retained audit evidence. The P20–P22 evidence manifest matches
all 71 files; cgltf/Jolt/glTF/animation fixture manifests also match. No old log
was overwritten by the audit. Existing P23–P25 evidence remains the owner's data.

Fresh checks: complete Release build/suite (one software graphics timeout),
focused eight-test GCC ASan/UBSan and TSan builds/runs (no suppressions; engine
workers enabled), hardware/software tutorial comparisons, two independent
non-mutating code probes, authored formatting, actionlint, generated-content and
tutorial-snippet checks. `verify.py` records commands and environments; JSON
receipts record exits and elapsed time. Raw logs are in this directory.

Historical P00–P22 scope is mapped to code, registered tests, retained local
acceptance and actual PR delivery. The new code review focuses on navigation
cancellation/publication, streaming lifetime/accounting, camera/cluster validation,
physics/vehicle integration and the sandbox's traversal/soak contract. This is a
source/evidence audit, not a claim to have line-reviewed every vendored dependency
or re-executed every historical matrix and OS checklist.

## Required order to finish

1. Fix AUD-01/AUD-02/AUD-03 with regression coverage; finish ongoing sandbox
   body/route/car-residency work without hiding recovery or resource growth.
2. Freeze/identify the final tree and recheck the full compiler/sanitizer/TSan
   matrix, software-renderer smoke and strict complete-workload budget capture.
3. Rerun P25's genuine multi-lap hours soak with comparable counters and source/
   binary identity; verify current 82-header/source/install/sample packages.
4. Publish/review the P23–P25 work. Activate hosted CI/protection and supported-OS
   checks; agree the outstanding reference budgets/agent targets, complete
   independent documentation/audio/controller acceptance, and merge dependencies
   in order. Gates A/B/C and tags remain gated by their original acceptance.

Audit evidence secret scan: 10 generic-key detections were manually verified as
generated source SHA-256 fingerprints; **0 confirmed credentials**. The scanner
exit 1 and all false-positive dispositions are retained in
[secrets-review.json](secrets-review.json), with the redacted raw report.
