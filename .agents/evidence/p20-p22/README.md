# P20–P22 implementation and acceptance evidence

2026-11-17. Branch `feat/production-readiness-p20-p22-jobs-scripting-streaming`,
[draft PR #16](https://github.com/NovrusShehaj/2D-3D-GameEngine/pull/16), stacked
on P18–P19 (#15, base `8338164`). Implementation commit `4ed8d67` follows
separate Lua vendoring (`9428a75`) and Jolt completion-backport (`98932fb`) commits.
Final cached-audio boundary fix: `6db77ee`, with a failing-before/passing-after
regression and focused GCC/Clang verification. Owner approved Lua/Q6, P22, this workstation, 128 MiB nominal streamed CPU/GPU
payloads and 2 ms main-thread streaming work/frame. Gate B remains NOT PASSED;
this is an implementation exception, not release or merge approval.

**Current status: implementation, matrix, reference captures, package checks,
required two-hour soak and additional ASan hour COMPLETE. Final whole-suite TSan
rerun after the last cached-audio fix passes **30/30**, as do all eight focused
compiler/sanitizer checks. Overall phase delivery remains PARTIALLY COMPLETE
because prerequisite/hosted/review gates are open.**

## Full local matrix

All **255 CTest executions** pass with no skips across nine configurations:

| Configuration | Tests | Result |
| --- | ---: | --- |
| GCC Debug | 27 | Pass |
| GCC Release | 27 | Pass |
| GCC ASan+UBSan | 27 | Pass; leak checking enabled |
| Clang Debug | 27 | Pass |
| Clang ASan+UBSan | 27 | Pass; leak checking enabled |
| GCC DevUI Debug | 30 | Pass |
| Clang DevUI Debug | 30 | Pass |
| GCC DevUI ASan+UBSan | 30 | Pass; leak checking enabled |
| GCC whole-suite TSan + DevUI | 30 | Pass; no reports suppressed |

[`matrix.json`](matrix.json) records counts, durations and exact environment.
Each `<configuration>-ctest.log` is the full summary; `<configuration>-LastTest.log`
retains stdout from successful tests, including job counts, Lua corpus, image
errors and shutdown counters. GCC 16.2.1, Clang 23.1.3, Linux x86_64; hardware/OS
inventory in [`environment.json`](environment.json). CMake 4.5.0, clang-format
18.1.8, actionlint 1.7.12. Local dependencies use documented offline prefixes.

Matrix graphics use a real X11 context with Mesa software rendering. For TSan,
`LP_NUM_THREADS=0` isolates Mesa's uninstrumented raster queue; engine, Jolt,
audio and decode workers remain enabled. No sanitizer suppression file is used.
The same driver setting is recorded for all matrix modes; this does not certify
Mesa's own multithreaded implementation. The normal Intel driver is used for
reference captures below.

## Strict reference workload and recording

[`reference-protocol.json`](reference-protocol.json): Intel i7-8665U, 24.8 GB
RAM, Intel UHD 620, Mesa 26.2.5, normal hardware driver, GCC Release; internal
render target 640x360. Compiler/test matrix finished, two low-rate streaming
soaks continue in the background. No CPU-frequency/affinity/system tuning.

| Capture | Observed result | Gate |
| --- | --- | --- |
| [`async-reference.log`](async-reference.log) | 11 texture/model/audio/duplicate publications; peak **1.05574 ms**, cached duplicates charge zero extra GPU bytes; zero GPU objects after cleanup | <=2 ms/pump |
| [`reference-flythrough.log`](reference-flythrough.log) | **1,201 frames, 390 loads, two rebases**, all three LODs and near/HLOD; peak **0.928506 ms**, **10,363,896 bytes** nominal residency+reservations; zero bodies/GPU objects at shutdown | <=2 ms/update and <=134,217,728 bytes |
| [`iteration.json`](iteration.json) | Actual LanternGame.cpp source-only Release compile: **4.376–4.623 s**, median **4.473 s** (three runs). Lua in-host reload **0.045205 ms**, 20 malicious cases rejected, 208 successful loads/reloads, 14,546 retained VM bytes | Iteration evidence; no language-speedup gate |

The packed reference world is **331,761,688 bytes**, 262,144 cells of 17x17
samples spaced two metres apart. Its size/hash and exact generation command are
in the protocol. Each 32 m cell is decoded into three terrain meshes and a
static house proxy. The archive is read in bounded ranges, never loaded in full.
The memory ceiling covers nominal owned streamed CPU/GPU/physics payloads and
reservations; metadata, allocator/driver/OS overhead and unrelated game memory
are excluded. Admission cannot preempt an individual GL call; actual overruns
are exposed, not clamped. The strict command asserts every measured update.

![Reference terrain and static houses](flythrough.png)

[10-second fly-through recording](flythrough.mp4), every sixth rendered frame
encoded at 20 fps. This is an automated reference capture, not human input.
`StreamingImages` separately compares analytic planar LOD images (error
0.000410156), terrain 640/64 triangles and prop 36/24 triangles, with zero leaked
GPU resources. Full successful stdout is in the matrix LastTest logs.

The iteration comparison measures a real C++ translation-unit rebuild after a
gameplay edit, excluding link/restart/edit time, against a small Lua module reload
in a running host. They are different module workloads; no general language
speedup is claimed. [`iteration-under-load.json`](iteration-under-load.json)
retains the earlier 8.34–10.69 s compiler measurements under concurrent builds.

## Real-time soak acceptance

Both real-time runs exited **0**. [`soak-results.json`](soak-results.json) records
parsed durations/counters, native-sanitizer status and final source-asserted zeros.
The immutable Release binary and its five core-source hashes match
[`soak-source-fingerprint.json`](soak-source-fingerprint.json). The cached-audio
fix touches neither those streaming/physics sources nor the soak workload.

| Soak | Actual seconds | Updates | Loads | Result |
| --- | ---: | ---: | ---: | --- |
| [`Release`](two-hour-soak.log) | **7,200.02** | 355,366 | 54,142 | Exit 0, zero final cells/reservations/bodies |
| [`ASan+UBSan`](asan-hour-soak.log) | **3,600.02** | 174,184 | 27,072 | Exit 0, zero final resources, no sanitizer/leak findings |

Both perform repeated full-width traversal with fixed physics updates, load,
cancellation, unload and origin shifts. Peak live residency is eleven cells;
peak nominal resident+reserved payloads **5,519,716 bytes**. Final assertions require
residentCells=0, pendingCells=0, residentBytes=0, reservedBytes=0 and physicsBodies=0.
These CPU/Jolt soaks are separate from the actual GPU fly-through; no two-hour
GPU-render soak is claimed.

The runs began during concurrent compiler/sanitizer activity. Raw diagnostic
maxima are **25.2871 ms / 176 overruns** (Release) and **11.4044 ms / 211 overruns**
(ASan). They are preserved, not presented as 2 ms reference passes. The separate
strict Release fly-through above asserts every update against the agreed budget.

[`soak-rss.log`](soak-rss.log) samples process RSS every 30 s, beginning about
19 minutes into the Release soak: 41,590,784 bytes initially, plateauing at
**42,147,840 bytes**; the last 60 samples are identical. The 557,056-byte warmup
increase is allocator/page residency, not a claim of exactly constant RSS. Native
ASan/LSan teardown and ownership counters verify cleanup; nominal streamed payload
accounting and total process RSS remain distinct measurements.

## Defects found and verified fixes

- Jolt 5.6 completion publication: original whole-suite TSan report in
  [`diagnostic-tsan-jolt-before.log`](diagnostic-tsan-jolt-before.log). Exact
  upstream 5.7 ordering/capture-lifetime backport is recorded in
  `third_party/jolt/`. [`jolt-barrier-before.log`](jolt-barrier-before.log)
  fails the late-registration/captured-state test; the patched
  [`after log`](jolt-barrier-after.log) passes 1,000 iterations with two workers.
  The final full TSan suite is clean, including real physics stepping.
- [`tsan-positive-control.log`](tsan-positive-control.log) detects a deliberate
  data race (expected exit 66); its small source is retained as `.cpp.txt` so it
  is not part of engine tests/builds. No detector disablement or suppression.
- Initial Mesa driver report is retained in
  [`diagnostic-tsan-mesa.log`](diagnostic-tsan-mesa.log). Isolating only driver
  raster workers preserves instrumented engine concurrency; this is a driver
  validation limitation, not a claim that the external queue is race-free.
- Initial Debug and Release long soaks failed around 37.5 minutes/16,927 loads,
  **not two-hour passes**. Their raw diagnostic logs are retained. A fresh-symbol
  [`paused-churn backtrace`](diagnostic-paused-churn-backtrace.log) identifies
  `JPH::QuadTree::AllocateNode` / out-of-nodes while paused body changes defer
  broadphase maintenance. Periodic maintenance fixes it; the separate
  30,000-load paused regression passes in [`paused-churn-after.log`](paused-churn-after.log).
  The corrected soak also calls physics Step; the paused regression ensures that
  stepping is not masking the fix. Original overwritten-executable core symbols
  were not trusted; no core dump is committed.

## Final cached-audio limit regression

A host-side source-file replacement can leave a larger old AudioAsset cached.
The Lua adapter now checks both the current file and the actual cached encoded
bytes, releases its temporary cache reference on rejection, and starts no voice.
[`cached-audio-before.log`](cached-audio-before.log) runs the new regression
against the previous installed library and fails as expected (exit 1). All eight
`final-scripting-<configuration>.log` files pass with the fix; the final full
30-test TSan rerun also includes this case. Source-candidate and refreshed
relocated-consumer checks pass in [`final-source-scripting.log`](final-source-scripting.log)
and [`final-installed-consumer.log`](final-installed-consumer.log).

The eight original full-suite summaries remain measurements on `4ed8d67`;
`matrix.json` identifies the follow-up regression scope. The final TSan summary
is refreshed after `6db77ee`. Capture/soak streaming code is unchanged.

## Packaging, provenance and static gates

- [`package.log`](package.log): installed then relocated package consumer runs;
  **72 installed public headers** compile standalone without implementation
  headers; exported targets contain no source/dependency paths. Installed cooker
  runs; Lua/Jolt notices and the backport are retained; DevUI/test seams absent.
- [`source-ctest.log`](source-ctest.log): fresh source extraction builds and
  passes all 27 tests. [`source-affected-ctest.log`](source-affected-ctest.log):
  after final failure-path test refresh, all seven affected tests pass. Final
  implementation code is unchanged; evidence/doc metadata is not a build input.
- [`lua-source-provenance.json`](lua-source-provenance.json): official archive
  SHA256 and 63 byte-identical vendored source files. Lua licence/advisory review
  and semantic limitations are recorded in THIRD_PARTY.md; no native process
  isolation claim is made.
- [`shipping-isolation.log`](shipping-isolation.log): Engine/OpenWorld/Scene3D/
  Platformer2D have no ImGui symbols, with DevUI as the positive control.
- [`format.log`](format.log), [`actionlint.log`](actionlint.log): exit 0. Vendored
  upstream code and raw logs retain their original bytes; authored C++ formatting
  includes the new tools root.
- Redacted history/tree secret scans: exit 0, empty JSON reports. These are
  point-in-time checks; no credential values are retained.

[Author self-review](self-review.md) records ownership, failure paths, dependency
provenance and evidence limits; review/cooling remains open.

## Hosted execution and remaining gates

[Actions run 81](https://github.com/NovrusShehaj/2D-3D-GameEngine/actions/runs/44046869193)
on implementation commit `4ed8d67`: fourteen jobs refused **before starting** due
to account billing/spending limits. Workflow tools return no steps/logs (404);
[`hosted-checks.json`](hosted-checks.json) retains the API annotations. The
workflow_dispatch-only two-hour job is correctly skipped for a PR event. An
independent GitGuardian app check succeeds; this is not a hosted engine-test pass.

Gate B, supported-OS/driver acceptance, hosted execution, review and the 24-hour
cooling period after the final push remain open. No merge, release tag, Gate C
pass or overall 100% production-readiness claim is made. The roadmap tracks
implementation/local acceptance separately from those external gates.
