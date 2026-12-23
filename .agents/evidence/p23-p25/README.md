# P23–P25 implementation and acceptance evidence

2026-11-17/18. Owner-requested combined branch
`feat/production-readiness-p23-p25-sandbox-gate-c`, stacked on the P20–P22 branch
([#16](https://github.com/NovrusShehaj/2D-3D-GameEngine/pull/16), `8317d25`), so it
contains P10–P25. Published as [draft PR #17](https://github.com/NovrusShehaj/2D-3D-GameEngine/pull/17) against the P20–P22 branch. Hosted [run 83](https://github.com/NovrusShehaj/2D-3D-GameEngine/actions/runs/44298920981) on `4768206`: all 15 executable jobs were refused by Actions billing before any step ran ([raw jobs and annotations](hosted-ci-run-83.json)); no hosted result exists. All runs below use the owner-agreed P20/P22 reference
workstation ([`environment.log`](environment.log): Intel i7-8665U, 8 threads,
24 GB, Intel UHD 620 with Mesa 26.2.5 iris, Linux 7.2, GCC 16.2.1, Clang 23.1.3,
CMake 4.5.0). No CPU-frequency, affinity or system tuning was applied. Nothing here
certifies Windows, macOS, other GPUs, hosted CI, physical controllers or audible
output.

**Status:** P23, P24 and P25 are implemented. The 2026-11-18 audit's code
findings AUD-01–03 are fixed with regressions, and its acceptance gaps
AUD-04/05 now have final-snapshot evidence: a nine-configuration matrix at
327/327, strict walking-and-driving budget runs (one lap at the snapshot, three
laps at the final head), a five-lap two-hour soak, packages and a source
candidate. All three phases remain **PARTIALLY COMPLETE**
and **Release Gate C is NOT PASSED** (roadmap §12.3): Gates A/B are not passed (C1);
no agent count, target frame time or full-game budget is agreed (C5/C7); P24
per-feature budgets are proposals (ADR 0011); hosted CI, other OSes and
review/merge are open.

## Commits

| Commit | Content |
| --- | --- |
| `bc0e32d` | Pin Recast/Detour v1.6.0 (archive SHA-256, zlib notice) |
| `fb2cf98` | P23: Jolt wheeled vehicles, tiled navmesh/crowd, behaviour trees, traffic/crowd LOD, foot IK |
| `b4cef73` | P24: clustered lighting, SSAO/SSR/probes, fog/time of day/weather, occlusion culling, environmental audio |
| `bbe9166` | P25: OpenWorld sandbox, traversal tests, packaging and CI job definitions |
| `8155f15` | DetourCrowd proximity-hash overflow fix, deterministic sandbox streaming, soak lap output |
| `4203d59` | Streaming forward progress under an exhausted budget, parked-car residency, traffic/autopilot deadlocks |
| `c9c4cf9` | **AUD-01/02/03**: bounded navigation cancellation and retried rejections; whole-sandbox streaming time and payload accounting; camera validation |
| `603579e`, `ff302e2` | Streaming time per component and per cell upload (hitch attribution) |
| `e4dc841` | Sync-free mesh/model construction for streamed uploads (deferred error check) |
| `13cdea6` | OpenWorld runs Mesa's GL dispatch on the main thread by default |
| `f7ed054` | Budget counts streaming work; OS preemption reported separately; consumer extended |
| `50d29c9` | Job workers use `SCHED_BATCH` on Linux (no wakeup preemption of the submitter) — **matrix, soak and strict-lap snapshot** |
| `2214e05` | OpenWorld `--perf-csv` rows match the header (adds `stream_cpu_ms`) — **final head** |

## Audit findings (2026-11-18) and remediation

| Finding | Fix | Regression / proof |
| --- | --- | --- |
| AUD-01 navigation cancellation escaped `maxPending` | `NavTileStreamer` keeps replaced/removed builds in a retired list until their job finishes and counts them against `maxPending`; queued builds are skipped on cancellation and drop their geometry; `Request` returns false at capacity. The sandbox retries rejected tiles each tick. | `navigation` test `CancellationChurn` (blocked worker, 32 requests at `maxPending=1`: 1 accepted, 31 rejected, 1 geometry owner, capacity restored). The audit's own probe, relinked against the fixed library, no longer reproduces: [`aud01-navigation-cancellation-probe-after.log`](aud01-navigation-cancellation-probe-after.log) (`queued_navigation_jobs=1 retained_geometry_owners=1`; the probe exits 0 only when the defect reproduces). `openworld-traversal` asserts `nav_rejected=0`, no outstanding retries and nonzero tile bytes. |
| AUD-02 budgets omitted navigation | Per-tick streaming time now covers world update, rebase, cell uploads/unloads and navigation pump/retries; `streamBytes` adds published tile bytes, retained build inputs and 64 KiB per in-flight build. The CLI sums all fixed ticks since the previous frame. | Strict full lap below (both modes, real time, real GL). Settle mode in `openworld-traversal` is deterministic and is not a hitch-budget pass. |
| AUD-03 infinite FOV → NaN-to-int UB | `ValidateCamera` (finite vectors, FOV, aspect, near/far ratio, non-parallel up) throws `std::invalid_argument` in `BuildLightClusters`, `ClusterOf` and `Renderer3D::Render`; cluster and occlusion conversions clamp in float before converting. | `render3d-advanced-unit`: 13 invalid-camera mutations, NaN `ClusterOf`, extreme finite lights, near-plane occluder. Audit probe with `-fsanitize=undefined,float-cast-overflow`: [`aud03-cluster-camera-probe-after.log`](aud03-cluster-camera-probe-after.log) (`rejected: invalid camera`, exit 0). |
| AUD-04 one-lap soak | New fingerprinted two-hour real-time soak with per-lap and per-minute memory lines and an external RSS sampler | [Soak](#two-hour-real-time-soak-c6) below |
| AUD-05 no final all-green snapshot | Final matrix on a clean committed tree | [Matrix](#final-local-matrix-50d29c9) below |
| AUD-06 Clang Recast warning | Scoped `-Wno-nontrivial-memcall` on the vendored `recast_nav` target only, enabled by a compiler check (`ENGINE_HAS_NONTRIVIAL_MEMCALL_WARNING`); authored code keeps `-Werror` | All Clang configurations below build with 0 warnings. The original diagnostics remain in [`diagnostic/matrix-earlier-snapshots/`](diagnostic/matrix-earlier-snapshots/README.md). |

The audit's own evidence is preserved unchanged in
[`../roadmap-audit-2026-11-18/`](../roadmap-audit-2026-11-18/README.md).

## Final local matrix (`50d29c9`)

[`matrix-summary.log`](matrix-summary.log): clean committed tree, offline
Recast/Jolt/ImGui sources, `ENGINE_WARNINGS_AS_ERRORS=ON`, full CTest with
`--no-tests=error`, ASan leak checking on, UBSan and TSan `halt_on_error=1`, no
suppression files. **327/327 CTest executions pass; 0 compiler warnings.**

| Configuration | Tests | Driver | Wall time |
| --- | ---: | --- | ---: |
| GCC ASan+UBSan | 35/35 | Intel iris | 796 s |
| Clang ASan+UBSan | 35/35 | Intel iris | 743 s |
| GCC DevUI ASan+UBSan | 38/38 | Intel iris | 804 s |
| GCC whole-suite TSan + DevUI | 38/38 | llvmpipe, `LP_NUM_THREADS=0` | 1490 s |
| GCC Debug | 35/35 | Intel iris | 172 s |
| GCC Release | 35/35 | Intel iris | 72 s |
| Clang Debug | 35/35 | Intel iris | 215 s |
| GCC DevUI | 38/38 | Intel iris | 226 s |
| Clang DevUI | 38/38 | Intel iris | 216 s |

Per configuration: `<cfg>-configure.log`, `<cfg>-build.log`, `<cfg>-ctest.log`
and `<cfg>-LastTest.log` (stdout of every passing test, including traversal
counters). The `LastTest` logs contain no ThreadSanitizer, AddressSanitizer,
LeakSanitizer or UBSan report. TSan runs Mesa's software rasteriser with its
uninstrumented raster threads disabled (as in P20–P22); engine, Jolt, job, audio
and decode workers stay enabled. An earlier TSan run on the hardware driver reported
races with frames only inside Mesa's uninstrumented `libgallium`
([`diagnostic/tsan-hardware-driver-ctest.log`](diagnostic/tsan-hardware-driver-ctest.log)).
The software-driver setting avoids them; it does not certify Mesa itself.

**Disclosed concurrency:** to fit the schedule, the matrix (08:23:50–09:42 UTC)
ran at the same time as the soak below. Timing-sensitive tests still passed;
the soak's frame rate and wall-clock streaming peaks during that window are
affected (see soak).

## Final head (`2214e05`) compared with the matrix snapshot

`git diff 50d29c9 2214e05` touches only `samples/OpenWorld/main.cpp`, the
OpenWorld executable's CSV and memory-line output. No CTest runs that file.
At the final head:

- the OpenWorld target is rebuilt with `-Werror` in all nine matrix configurations
  ([`final-head-openworld-builds.log`](final-head-openworld-builds.log));
- the full Release build and suite are rerun
  ([`final-head-release-ctest.log`](final-head-release-ctest.log));
- the strict loop, visual captures, packages, source candidate and static gates
  below are rerun.

## Strict budget lap (C2)

`OpenWorld --demo --verify-budgets --check-resources --null-audio --fps 60`,
real time and real GL at 1280x720, one complete autopilot lap: walk through town,
drive both highways end to end, walk back. Budgets are the owner-agreed P20/P22
limits applied to the whole sandbox: **≤128 MiB streamed payloads** (terrain,
bodies, GPU meshes, navigation tiles, retained build inputs and in-flight
reservations; metadata, driver and allocator overhead excluded) and **≤2 ms
main-thread streaming work per rendered frame**. A frame fails when its streaming
thread-CPU time exceeds 2 ms, or its wall time exceeds 2 ms while the thread
blocked voluntarily. Wall-clock overruns caused only by involuntary preemption
are counted and printed but do not fail the run.

| Log | Result |
| --- | --- |
| [`strict-lap-release.log`](strict-lap-release.log) + [CSV](strict-lap-release-perf.csv.gz) (`50d29c9`) | **PASS.** 72,215 ticks / 70,416 frames, 3.89 km walked, 7.84 km driven, 3,618 loads, 32 origin rebases; streaming peak **1.32 ms wall / 0.98 ms CPU**, p99 0.49 ms, **0 preempted overruns**; peak payload **38,945,008 bytes**; 0 recoveries; clean shutdown (0 GPU objects, assets, voices) |
| [`strict-loop-final-head.log`](strict-loop-final-head.log) + [CSV](strict-loop-final-head-perf.csv.gz) (final head `2214e05`, run alone after a two-minute cool-down, `--loop --seconds 3720`) | **PASS, three complete laps** in 62 min: 223,200 ticks / 219,871 frames, 11.7 km walked, 25.5 km driven, 11,252 loads, 101 rebases. Streaming p99 0.50 ms; peak **1.70 ms CPU**, with 0 frames over 2 ms of CPU. **7 preempted-only overruns** (2.12–3.90 ms wall, 0.27–1.42 ms CPU, 1–18 involuntary switches, no voluntary blocking). Peak payload 39,463,944 bytes; 0 recoveries; clean shutdown; commit, binary and archive fingerprints identical at both ends |
| [`strict-lap-release-glthread-on.log`](strict-lap-release-glthread-on.log) + CSV (`50d29c9`, `mesa_glthread=true`) | Comparison, **FAIL** at tick 7,469: 2.09 ms streaming CPU in a frame that uploaded two cells, plus 2 preempted overruns. This is why OpenWorld defaults to `mesa_glthread=false` on Linux. |

Frame timing, `50d29c9` lap: interval median 16.86 ms, p95 19.48 ms, p99
21.96 ms; GPU median 13.89 ms, p99 21.50 ms; main-thread CPU median 1.15 ms,
p99 2.46 ms. Final-head loop: interval 16.82 / 17.50 / 20.91 ms (p50/p95/p99);
GPU 13.63 / 20.56 ms (p50/p99); CPU 1.09 / 3.39 ms (p50/p99). The sandbox is
GPU-bound on the UHD 620 and does not hold 60 Hz at p99. No frame-time target is
agreed, so this is reported, not gated.

The single `50d29c9` lap had no preempted overruns. The longer final-head run
shows that involuntary preemption still happens on this desktop at about two
frames per lap, even with `SCHED_BATCH` workers. The streaming work in those
frames stayed under 2 ms, so they pass the agreed limit, which is worded as
"2 ms main-thread streaming *work* per frame". Read as a pure wall-clock limit,
the run would fail at 3.90 ms. Holding a wall-clock limit would need further
scheduling isolation, such as fewer or lower-priority workers, or real-time
priority. That interpretation is the owner's decision (roadmap Q9).

The 50d29c9 CSV's header names 19 columns, but each row has 17 values: there are
no `stream_world_ms`/`stream_nav_ms` values. Its actual columns are `frame,
cpu_ms, interval_ms, gpu_ms, step_ms, stream_ms, stream_bytes, draws, triangles,
lights, culled, occluded, peds_near, cars_near, mode, speed_mps, hour`. The
final head fixes the writer.

### How the hitch budget was met (diagnostics)

The first strict laps after the AUD-02 fix failed. Each step is retained in
[`diagnostic/`](diagnostic/):

1. `c9c4cf9`/`603579e`/`ff302e2`: with whole-sandbox accounting, single frames
   took 2.18–2.29 ms, all inside the world streamer's update (navigation under
   0.002 ms). Timing each segment of each cell upload located the cost.
2. With Mesa's threaded dispatch, every `glGet*`/`glGetError` in mesh construction
   and the renderer's state guard forced a driver sync, and command batching
   copied upload data on the main thread. `e4dc841` removed the sync points
   (VAO/buffer binding save/restore only, one-time anisotropy query, errors
   checked at the next render); `13cdea6` disables glthread for OpenWorld by
   default.
3. With glthread off (`13cdea6`), the remaining overrun was 2.36 ms wall but
   0.76 ms thread CPU. The `f7ed054` breakdown shows where: in one upload of a
   passing lap, the navigation-tile submission took 1.70 ms wall but 0.28 ms CPU,
   with one involuntary context switch. The job worker woken by that submission
   preempted the main thread on its core. `f7ed054` separates work from
   preemption in the budget rule. Both of its laps pass with one preempted
   overrun each
   ([default](diagnostic/strict-lap-release-f7ed054-before-batch-workers.log),
   [glthread on](diagnostic/strict-lap-release-glthread-on-f7ed054-before-batch-workers.log)).
   `50d29c9` runs job workers under `SCHED_BATCH`, so a wakeup does not preempt
   the submitting thread. The `jobs-async` test checks that workers report
   `SCHED_BATCH` and the submitter keeps `SCHED_OTHER`. The strict lap on that
   commit has 0 preempted overruns.

## Two-hour real-time soak (C6)

[`soak-2h-realtime.log`](soak-2h-realtime.log),
[`soak-fingerprint.txt`](soak-fingerprint.txt), [`soak-rss.log`](soak-rss.log),
[`soak-perf.csv.gz`](soak-perf.csv.gz). Command:
`OpenWorld --archive openworld-128.pack --demo --loop --seconds 7200 --fps 60
--null-audio --check-resources --perf-csv soak-perf.csv`, run from a copy of the
`50d29c9` Release binary and its cooked archive. The run was real time on real
GL, from 08:23:42 to 10:23:44 UTC. Budgets are not enforced in this mode; it tests
stability and resource growth.

**Identity.** At both ends: commit `50d29c9`, source clean, binary
`a99c68ac…` (identical to the build tree's binary), archive `0fc903d1…`, and
`source_unchanged_since_start=yes`.

**Result: exit 0, no crash, clean shutdown.** 7,200 s, 432,000 fixed ticks,
410,493 frames, **five complete walking-and-driving laps** plus a partial sixth:
23.3 km walked, 47.0 km driven, 21,218 cell loads, 187 origin rebases,
0 recoveries. Peak streamed payload was 39,463,944 bytes. At shutdown,
`sandbox_clean=1` and 0 GPU objects, assets and voices remained.

| Lap | Elapsed (s) | Loads (Δ) | Bodies | Nav tiles | Resident cells | GPU objects | RSS (MB) |
| ---: | ---: | ---: | ---: | ---: | ---: | ---: | ---: |
| 1 | 1203.6 | 3,618 | 296 | 112 | 113 | 1,627 | 103.65 |
| 2 | 2389.7 | 7,143 (+3,525) | 295 | 112 | 113 | 1,627 | 105.41 |
| 3 | 3615.4 | 10,668 (+3,525) | 297 | 112 | 113 | 1,627 | 105.45 |
| 4 | 4806.3 | 14,193 (+3,525) | 300 | 112 | 113 | 1,627 | 106.66 |
| 5 | 6017.4 | 17,717 (+3,524) | 296 | 112 | 112 | 1,615 | 107.70 |

Each lap after the first loads 3,524–3,525 cells. Bodies, navigation tiles, resident cells,
GPU objects, assets (4) and voices (11) are the same at every lap boundary.
Bodies vary by a few traffic proxies, and lap 5 sampled one cell less. The
120 per-minute `memory` lines show `stream_bytes` cycling between 24 and 31 MB
with position along the route and never trending up. The external sampler's 120
readings, the first taken at process start, agree.

**RSS.** RSS rises from 94.9 MB at 60 s to 103.6 MB at lap 1. It then adds 4.05 MB over four laps in steps of
+1.76, +0.05, +1.21 and +1.04 MB, and is flat at 107.70 MB for the last
24 minutes. No logical resource grows with it. A headless probe isolates the
engine heap from the GL driver:
[`soak-heap-probe-headless.log`](soak-heap-probe-headless.log),
source [`soak-heap-probe.cpp`](soak-heap-probe.cpp). On the final-head libraries, it runs
eight deterministic laps of the same game code with no renderer and reads glibc
`mallinfo2` at each lap boundary. Heap in-use bytes stay within
**65.08–65.18 MB**, with no monotonic trend (lap 8 is lower than lap 7). RSS
after `malloc_trim` stays at 34.7–37.5 MB. The allocator's arena, which includes
free memory it keeps, grows from 68.9 to 72.7 MB over the eight laps, mostly
in the first three.
The final-head strict loop adds glibc heap figures to its lap and memory
lines. Real-GL values at its three lap boundaries:

| Lap boundary | Heap in-use | RSS | Heap reserved |
| ---: | ---: | ---: | ---: |
| 1 | 88.81 MB | 107.94 MB | 134.64 MB |
| 2 | 88.87 MB | 109.27 MB (+1.33) | 135.89 MB (+1.26) |
| 3 | 88.87 MB | 110.22 MB (+0.95) | 136.84 MB (+0.95) |

RSS rises in the same steps as the allocator's reserved heap while live bytes stay
flat. The growth is memory glibc keeps after frees (allocator fragmentation or
retention), not leaked objects. It is not shown to plateau beyond two hours; the
soak's last 24 minutes were flat.

**Streaming during the soak** (wall clock, not budget-checked): p50 0.161 ms,
p99 1.07 ms, p99.9 2.31 ms, max 32.18 ms. 566 frames exceeded 2 ms. **555 of
them fell while the full matrix compiled and ran on the same 8-thread machine**
(soak time 0–4,746 s). The other 11 came in the last 41 minutes, with a maximum
of 4.29 ms. The summary reports peak streaming CPU 3.62 ms and peak blocked or
preempted time 30.8 ms in single frames. The `50d29c9` binary does not write
per-frame CPU time, so those frames cannot be split into work and preemption,
and the soak supports no hitch-budget claim. Budget acceptance comes from the
strict runs, which ran alone. The average frame rate was 57.0 fps, lower during
the matrix window.

## Reference captures (C4, C5, P24)

Release `50d29c9`, Intel iris; [`captures-fingerprint.txt`](captures-fingerprint.txt).
These binaries do not contain the final head's only change (the OpenWorld CSV
writer).

| Capture | Result |
| --- | --- |
| [`vehicles.log`](vehicles.log) | Settle on 4 contacts; top speed 42.1 m/s with 0.18 m/s lateral slip; braking 42.1→0 m/s in 50.8 m; steering; 1.12 s jump landing on 4 wheels (min up 0.95); holds on a 15° slope (0.04 m drift) and climbs it; 15.4 m/s wall impact stops and reverses; deterministic hash; 0 failures |
| [`navigation-baseline.log`](navigation-baseline.log) | DetourCrowd, 30 Hz, 900 updates: LOD (≤128 near agents within 40 m) mean **0.154/0.401/0.590/0.824 ms** for 100/250/500/1000 agents (p99 1.06 ms at 1000); all-near 0.285/0.824/1.778/4.141 ms; 0 path failures |
| [`traffic-baseline.log`](traffic-baseline.log) | IDM traffic, 6x6 junctions, 60 Hz: 0.008/0.068/0.220 ms mean for 100/250/500 cars, minimum bumper gap 2.46 m, 0 failures |
| [`render-features.log`](render-features.log) | 1280x720, 300 frames, GPU timer deltas: clustered 512+4 lights −3.08 ms vs uniform 8+4; SSAO +4.12; SSR +2.47; probes +1.18; fog +4.49 ms; light binning 0.85 ms CPU; occlusion 2.02 ms CPU (408 draws culled, 0.40 ms GPU saved). All ADR 0011 **proposed** budgets pass. |

The render benchmark is thermally sensitive. Run straight after two strict laps,
light binning (1.62 ms) and occlusion (3.12 ms) exceed their proposed CPU budgets
([`diagnostic/after-strict-laps-thermal/`](diagnostic/after-strict-laps-thermal/render-features-after-two-laps.log));
the log above is after a two-minute cool-down. Path correctness, crowd, traffic
LOD and IK tests are part of every matrix configuration (`navigation`, `ai`,
`animation-ik`, `vehicles`). None of the agent counts above is an agreed C5
target.

## Visual evidence

Recorded at the final head `2214e05` by the autopilot, not human input, on
Intel iris with OpenWorld defaults
([`visual-captures.log`](visual-captures.log)). Capturing reads back every
recorded frame on the main thread, so these are not budget runs; the
recording's streaming peak is 7.4 ms wall.

- [`openworld-demo.mp4`](openworld-demo.mp4) (60 s, 960x540): the first 4,800
  rendered frames of the demo from 18:42 on an eight-minute day, with every
  fourth frame encoded at 20 fps. It shows the walk through town to the car,
  then driving into the night and rain.

![Six frames of the recording](openworld-screens.png)

![Noon and dusk, short uncapped runs at --hour 12 and --hour 18.8](openworld-noon-dusk.png)

![Committed P24 reference images: many lights, SSAO, SSR, reflection probe, fog](p24-feature-references.png)

## Packaging, provenance and static gates

All at the final head `2214e05` with a clean source tree:

- [`package-openworld.log`](package-openworld.log):
  `scripts/package_sample.py --sample openworld --verify` cooks the archive and
  packages `OpenWorld-0.1.0-linux-x86_64.tar.gz`. The packaged binary has no
  ImGui symbols, and 1,800 autopilot frames run from the extracted package with
  budgets enforced (peak 0.88 ms CPU) and a clean shutdown.
- [`package.log`](package.log): installs the Release tree and checks it.
  **82 installed public headers** (83 tracked minus 1 DevUI header) each compile
  standalone with `-Wall -Wextra -Wpedantic -Werror`. No private, DevUI or test
  headers are installed, and no installed file contains the source path. The
  licence, THIRD_PARTY and Recast notices are present. A consumer
  (`tests/consumer`, extended for navigation, behaviour trees, light clusters,
  camera validation and sky) builds and runs against the relocated prefix.
- [`source-ctest.log`](source-ctest.log): `scripts/source_archive.py` packs
  498 files from the authored roots; only `.agents/` and `.cursor/` are left
  out. A fresh extraction configures offline with `-Werror`, builds with
  0 warnings and passes all 35 tests.
- [`final-head-release-ctest.log`](final-head-release-ctest.log): full Release
  suite at the final head, 35/35.
- [`format.log`](format.log) (clang-format 18.1.8),
  [`actionlint.log`](actionlint.log) (1.7.12),
  [`generated-content-check.log`](generated-content-check.log) (OpenWorld,
  Scene3D and Platformer2D generators leave the tree unchanged) and
  [`tutorial-snippets.log`](tutorial-snippets.log): exit 0.
- [`shipping-isolation.log`](shipping-isolation.log): OpenWorld, OpenWorldCore,
  Scene3D, Platformer2D and both Engine libraries contain no ImGui symbols;
  DevUI is the positive control.
- [`history-secret-scan.log`](history-secret-scan.log) /
  [`tree-secret-scan.log`](tree-secret-scan.log): gitleaks 8.30.1 over all refs
  and over the working tree before the evidence commit. History: 109 commits, **no leaks**. Tree: 10 `generic-api-key`
  hits (exit 1), all SHA-256 source fingerprints in the audit's
  `starting-state.json`/`final-state.json`. They are the same 10 file/line
  findings the audit dispositioned as false positives;
  [`tree-secret-scan-review.json`](tree-secret-scan-review.json) records each
  one. **0 confirmed credentials.**
- [`environment.log`](environment.log): hardware, OS, driver and toolchain
  inventory.

Absolute paths in the logs written for this phase are redacted: `<repo>` is the
repository root, `<scratch>` is the session's scratch directory and `<home>` is
the user's home directory. The audit's own evidence directory is unchanged.

## Other retained evidence

- [`streaming-starvation-before.log`](streaming-starvation-before.log) /
  [`-after.log`](streaming-starvation-after.log): the `4203d59` forward-progress
  fix. An exhausted streaming budget starved requests and uploads before it
  (`loads=0`, exit 1); afterwards the bounded loads progress.
- `diagnostic/`: superseded matrix runs (including the sanitizer traversal
  starvation and hardware-driver TSan reports the audit reviewed), the first
  one-lap soak the audit reviewed (AUD-04), a soak stopped at `4203d59` when
  audit fixes were needed, and every failed or superseded strict lap with its
  commit in the file name.

## Not established here

- Gates A and B (C1); hosted CI (Actions billing refuses jobs before any step);
  Windows/macOS; other GPUs; audible output; controllers.
- An agreed agent count and target frame time (C5), full-game frame budgets and
  approval of the ADR 0011 per-feature budgets (C7). The UHD 620 sandbox is
  GPU-bound at about 22 ms p99.
- Independent review and merge; no version or tag.
