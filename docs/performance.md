# Foundation CPU measurements

Five uninstrumented Release runs, GCC x86_64 Linux. Raw samples: `.cursor/evidence/verified-benchmark-1.csv` through `verified-benchmark-5.csv`; CPU/OS/compiler inventory: `.cursor/evidence/environment.json`. Those runs were recorded on the original completion host, so treat the absolute numbers as indicative and re-run `FoundationBench` on your own machine before comparing. Each case warms up 10 times then records 101 samples. Table values are medians across the five per-run medians and p95s; units are ns per indicated operation. Pool pair means allocation plus deallocation; input burst means a full frame with 256 taps, supplementary Unicode scalars and scroll events. Linear fill includes Clear and exhaustion; pool Clear includes occupancy reset and free-list rebuild. Outputs are consumed via volatile storage. Harness sample vectors are reserved before measurement. Pool allocation/free batches use preallocated pointer vectors and prepare their state outside the timed interval.

| Case | Median ns | p95 ns |
| --- | ---: | ---: |
| pool_pair_4096_1 | 5.154 | 5.164 |
| pool_clear_4096_1 | 40.000 | 42.000 |
| pool_allocate_4096_1 | 2.781 | 2.812 |
| pool_free_4096_1 | 2.797 | 2.812 |
| linear_clear_4096_1 | 14.000 | 15.000 |
| linear_fill_4096_1 | 2.047 | 2.156 |
| pool_exhausted_4096_1 | 1.051 | 1.054 |
| pool_pair_4096_8 | 5.154 | 5.164 |
| pool_clear_4096_8 | 38.000 | 40.000 |
| pool_allocate_4096_8 | 2.797 | 2.812 |
| pool_free_4096_8 | 2.797 | 2.922 |
| linear_clear_4096_8 | 14.000 | 15.000 |
| linear_fill_4096_8 | 2.047 | 2.125 |
| pool_exhausted_4096_8 | 1.051 | 1.054 |
| pool_pair_4096_16 | 5.153 | 5.164 |
| pool_clear_4096_16 | 38.000 | 40.000 |
| pool_allocate_4096_16 | 2.781 | 2.797 |
| pool_free_4096_16 | 2.797 | 2.812 |
| linear_clear_4096_16 | 14.000 | 15.000 |
| linear_fill_4096_16 | 2.016 | 2.062 |
| pool_exhausted_4096_16 | 1.051 | 1.054 |
| pool_pair_65536_1 | 5.153 | 5.163 |
| pool_clear_65536_1 | 1018.000 | 1039.000 |
| pool_allocate_65536_1 | 2.666 | 2.687 |
| pool_free_65536_1 | 3.244 | 3.318 |
| linear_clear_65536_1 | 14.000 | 15.000 |
| linear_fill_65536_1 | 1.693 | 1.710 |
| pool_exhausted_65536_1 | 1.025 | 1.029 |
| pool_pair_65536_8 | 5.024 | 5.034 |
| pool_clear_65536_8 | 989.000 | 1022.000 |
| pool_allocate_65536_8 | 2.603 | 2.624 |
| pool_free_65536_8 | 3.141 | 3.196 |
| linear_clear_65536_8 | 13.000 | 15.000 |
| linear_fill_65536_8 | 1.669 | 1.686 |
| pool_exhausted_65536_8 | 1.024 | 1.027 |
| pool_pair_65536_16 | 5.025 | 5.034 |
| pool_clear_65536_16 | 991.000 | 1019.000 |
| pool_allocate_65536_16 | 2.599 | 2.622 |
| pool_free_65536_16 | 3.136 | 3.180 |
| linear_clear_65536_16 | 13.000 | 15.000 |
| linear_fill_65536_16 | 1.671 | 1.684 |
| pool_exhausted_65536_16 | 1.025 | 1.027 |
| input_idle | 27.345 | 27.622 |
| input_burst_256 | 1403.000 | 1408.000 |
| application_null_start_stop | 2228.000 | 2315.000 |

## Interpretation and limits

The original prototype did not compile and had no timed baseline, so these are initial measurements, not measured speedups. The hypothesis that pool free-list scanning could scale poorly motivated one occupancy byte per slot; Allocate/Deallocate now do constant work. Linear Clear is constant time; pool Clear grows with capacity, as the measurements show. AllocationProbe verifies no C++ allocations during steady allocator handout/free/Clear; backing counters verify native backing ownership. Text remains bounded to 4096 bytes and frame-reset, with allocation failure tested. No logging optimization speedup is claimed.

The null lifecycle case performs 111 real GLFW null-window construction/destruction cycles per run (10 warmup plus 101 samples), with zero remaining engine backings after each run. It has no GL context, GPU, controller or swap interval and does not measure end-to-end frames. Fake-platform correctness separately checks exact window destruction and callback detach counts. Sanitizer correctness is verified by the ASan+UBSan suite. Physical graphics beyond the 120-frame textured-quad smoke and tolerance-based llvmpipe image tests, vsync-on pacing, and vsync-off rendering remain UNVERIFIED.

The runner was not isolated or frequency-pinned. Earlier retained runs showed lifecycle medians of 2283–3873 ns; this variation prevents attributing differences to code. Investigate >10% median or >20% p95 regression only on a controlled same-host baseline. No universal FPS promise is supported.

Reproduce after a Release configure: enable `-DENGINE_BUILD_BENCHMARKS=ON`, build, then run `FoundationBench --null-lifecycle` five times with GLFW 3.4+ null-platform support. On ordinary GLFW CI use FoundationBench without that flag for CPU cases. Raw CI artifacts are configured but remote upload/execution is unverified. Sanitized benchmark configurations are rejected.

## P20–P22 streaming and iteration reference (2026-11-17)

The owner approved this Intel i7-8665U / UHD 620 Linux workstation, 128 MiB of
nominal streamed CPU/GPU asset payloads plus reservations, and 2 ms/frame of
main-thread streaming work. These limits apply to the reference workload;
they do not pass Gate A/B or promise a total frame time, total process RSS or
hard real-time scheduling. Source and raw results are in
[the phase evidence](../.agents/evidence/p20-p22/README.md).

GCC Release, normal Intel hardware driver (Mesa 26.2.5), 640x360 internal render
target, no CPU-frequency/affinity tuning. The compiler/test matrix had finished;
two low-rate streaming soaks continued in the background.

| Workload | Result |
| --- | --- |
| Async texture/model/audio publication, concurrent image duplicates | 11 pumps; peak 1.05574 ms; no extra GPU bytes for cached duplicates; zero GPU resources after cleanup |
| StreamingFlythrough (P22 `OpenWorld`) strict-budget fly-through | 1,201 frames; 390 loads, two rebases, all three LODs plus near/HLOD; peak 0.928506 ms, 10,363,896 nominal bytes; zero bodies/GPU resources after shutdown |
| Actual LanternGame.cpp source-only compile (three runs) | 4.376–4.623 s, median 4.473 s; excludes link/restart/edit time |
| Small Lua module in-host reload | 0.045205 ms in the recorded baseline; different module workload, not a general language speedup claim |
| Real Release cell load/unload/rebase soak | 7,200.02 s, 355,366 updates, 54,142 loads; zero final resident/pending cells, reservations and bodies |
| Additional ASan+UBSan cell soak | 3,600.02 s, 174,184 updates, 27,072 loads; clean exit and native leak checking |

The archive is 331,761,688 bytes / 262,144 cells; it is read in bounded ranges.
Payload ceilings exclude catalog/STL/driver/OS overhead and unrelated game state.
The long CPU/Jolt soaks started during concurrent compiler/sanitizer activity:
they report 25.2871 ms (Release) / 11.4044 ms (ASan) maximum streaming update time,
with overruns retained in the logs. Those are diagnostic stress observations;
the separate strict reference fly-through asserts the agreed 2 ms budget on
every update. Admission cannot preempt a driver call or OS scheduling delay.

Release RSS monitoring began about 19 minutes into the soak: 41,590,784 bytes,
then a plateau at 42,147,840 bytes (last 60 samples identical). Allocator/page
warmup is distinct from a leak; final ownership assertions and the instrumented
hour check native cleanup. These CPU/Jolt soaks are separate from the real-GPU
fly-through; no two-hour GPU-render soak is claimed.

## P23–P25 sandbox, AI and rendering reference (2026-11-18)

Same workstation (i7-8665U, UHD 620, Mesa 26.2.5 iris, X11/XWayland), GCC
Release, commit `50d29c9` (final-head loop: `2214e05`, which changes only the
OpenWorld CSV/memory output), no frequency/affinity tuning. Raw logs and CSVs are in
[the phase evidence](../.agents/evidence/p23-p25/README.md). The P20/P22
agreement (128 MiB streamed payloads, 2 ms/frame main-thread streaming work)
is applied to the whole sandbox; no OpenWorld frame-time, agent-count or
per-feature budget has been agreed (Gate C C5/C7, roadmap Q9).

| Workload | Result |
| --- | --- |
| OpenWorld strict lap (`--demo --verify-budgets --check-resources`, 1280x720) | 72,215 ticks / 70,416 frames; 3.89 km walked, 7.84 km driven, 3,618 loads, 32 rebases; streaming p99 0.49 ms, peak **1.32 ms wall / 0.98 ms CPU**, 0 preempted overruns; peak **38.9 MB** payloads incl. navigation; zero leaked bodies/tiles/GPU objects/assets/voices |
| Same lap, frame timing | frame interval median 16.86 ms, p95 19.48 ms, p99 21.96 ms (GPU median 13.89 ms, p99 21.50 ms); main-thread frame CPU median 1.15 ms, p99 2.46 ms. GPU-bound: not 60 Hz at p99 |
| Final-head strict loop (`2214e05`, `--loop`, three laps, 62 min) | 219,871 frames, 11.7 km walked, 25.5 km driven, 11,252 loads; streaming p99 0.50 ms, peak **1.70 ms CPU** (no frame over 2 ms CPU), 7 preempted-only overruns up to 3.90 ms wall; frame interval p50/p95/p99 16.82/17.50/20.91 ms |
| Two-hour real-time soak (`50d29c9`, no budget enforcement, overlapped the test matrix for 79 min) | 5 complete laps, 21,218 loads, 0 recoveries, flat per-lap resources; heap in-use flat; RSS +~1 MB per lap tracking allocator-reserved bytes, flat for the last 24 min |
| Comparison lap with `mesa_glthread=true` | fails at tick 7,469: 2.09 ms streaming CPU in a frame with two cell uploads, plus two preempted overruns |
| Crowd (Recast/DetourCrowd), 30 Hz, LOD ≤128 near | 100/250/500/1000 agents: 0.154/0.401/0.590/0.824 ms mean, p99 1.06 ms at 1000 (all-near 0.285/0.824/1.778/4.141 ms); 0 path failures |
| Traffic (IDM, 6x6 junctions), 60 Hz | 100/250/500 cars: 0.008/0.068/0.220 ms mean (p99 0.285 ms at 500); minimum bumper gap 2.46 m |
| RenderFeatureBench 1280x720, 300 frames (GPU deltas) | clustered 512+4 lights −3.08 ms vs uniform 8+4; AO +4.12; SSR +2.47; probes +1.18; fog +4.49; light binning 0.85 ms CPU; occlusion 2.02 ms CPU (saves 0.40 ms GPU here); all ADR 0011 proposed budgets pass |

The render benchmark is thermally sensitive: run straight after 40 minutes of
strict laps, light binning (1.62 ms) and occlusion (3.12 ms) exceeded their
proposed CPU budgets; after a two-minute cool-down they measure 0.85/2.02 ms.
Both logs are kept. Strict laps before the job-worker scheduling fix each had
one wall-clock overrun caused by a woken worker preempting the main thread;
they are retained as diagnostics.

## Gate A A10 frame-time capture

A10 asks for the 99th-percentile frame interval of the Lumen Leap playthrough
**on the owner-named reference machine**, at 1920x1080 with vsync off, against a
16.6 ms budget. The item is still open: the reference machines are named in
[ADR 0012](adr/0012-support-matrix-ci-and-save-compatibility.md), but no
measurement has been taken on them.

`scripts/frame_time_report.py` makes that measurement one command and one file,
so a reference-machine result can be attached to the gate record instead of
copied out of a console line:

```sh
cmake --preset release
cmake --build --preset release --target Platformer2D
python3 scripts/frame_time_report.py --build-dir build/release --runs 5
```

Each run is the sample's own scripted playthrough (`--demo --exit-on-victory
--check-resources --null-audio --size 1920x1080 --uncapped`), so it replays the
bundled recording through a real window, GL context and mixer, and fails on a
resource leak. The script writes `run-N.json` and `run-N.log` per run and a
`summary.json` under `build/evidence/a10` (override with `--out`). Use a distinct
output directory for each reference-machine capture you want to retain. Reusing
a directory invalidates its previous summary and removes only the previous
numbered capture reports/logs before starting. The child writes to a fresh
staging path for each run; only a successful, validated report is atomically
published, and the summary is published atomically only after all requested
runs succeed. On failure or interruption, completed current-run reports and
logs remain available for diagnosis, but no older or partial summary is
presented as the new capture. One capture at a time may use an output
directory; after a forcibly terminated process, use another `--out` directory
or remove `.frame-time-capture.lock` only after confirming no capture is running.
The summary records:

- interval p50/p95/p99 and max per run, plus the median and worst p99 across runs;
- the requested size and the framebuffer size the window actually got, as the
  first, last, minimum and maximum seen during the run, so a resize part-way
  through is visible rather than hidden behind a single sample;
- a `resolution_matches_request` verdict and a `resized_during_run` flag, so a
  HiDPI scale or a tiling window manager cannot be mistaken for 1920x1080;
- the effective vsync and frame-limiter state;
- the GL renderer string and the OS, kernel and CPU model. The hostname is
  deliberately **not** recorded, because this file is meant to be committed as
  evidence.

The script refuses a missing, malformed, or non-finite fresh report, one that
records vsync on, that ran at a different resolution than requested, that did not reach victory (unless `--seconds` asked
for a timed capture), that is missing the interval percentiles, or that is
shorter than `--min-frames` (default 1000), so a failed, truncated or
wrong-resolution run cannot be filed as a measurement. It never marks A10 as
passed: the summary carries `"reference_machine_named": false` and
`"a10_status": "not passed"` until a person updates the gate record.

`scripts/check_frame_report.py` validates the sample's JSON against the same
contract, so the C++ writer is covered by a test instead of by someone reading
the artifact. It runs as the `frame-report-schema` CTest entry (which includes
its own negative controls) and as a CI step on the captured report.

By default the script runs under `xvfb-run`, which uses Mesa's software
rasteriser. That is a smoke test of the capture path, not a GPU measurement.
On the reference machine pass `--no-xvfb` to run on the real display and GPU;
`summary.json` names the renderer that actually ran, so a software result cannot
be mistaken for hardware.

Two local captures on the audit VM (`llvmpipe`, 1920x1080, vsync off, this is
**not** the reference machine and does not pass A10) recorded 7,614 and 7,410
frames with interval p99 9.376 ms and 10.103 ms, p50 6.851/7.059 ms and max
20.871/20.357 ms. They exist to prove the command works end to end.

## Gate B B7: fresh Scene3D frame evidence

Build the Release sample, then capture its full bundled replay:

```sh
python3 scripts/scene3d_frame_time_report.py --build-dir build/release --runs 5 --no-xvfb
```

For a multi-config build include `--config Release`. Omit `--no-xvfb`
to use an Xvfb display for software-rendered diagnostic runs; the JSON names
the actual GL renderer and version. For a package use the executable directory
as `--build-dir`, and supply `--asset-root` if assets are not beside it.
The capture explicitly selects the asset root and records SHA-256 fingerprints
of the executable, demo and optional package manifest (identity, not package
integrity attestation). Never copy diagnostic numbers into a gate-pass record.

Each run writes a fresh `run-N.json` and log; `summary.json` is published
atomically only after the entire capture succeeds. The runner rejects a
failed/short/invalid replay, resize, wrong framebuffer dimensions, or changed
input identity, and records whether the numerical 16.6 ms budget was met.
The default capture uses uncapped rendering, vsync off, 1920×1080, null audio
and resource checks. A reduced-resolution diagnostic does not qualify B7.

Interval and application CPU percentiles exclude the first initialization
frame. GPU values measure only Renderer3D timestamped passes, not UI, swap or
presentation. Timestamp queries are asynchronous: result frame indices pair
each unique GPU result with the CPU observation from the measured frame, not
the frame receiving it. Missing samples remain missing, including the final
ring's outstanding results. `renderer_gpu_ms` and `paired_frame_cpu_ms` are
null if no matching results are available; the report includes coverage and
maximum observation lag. Neither coverage nor a software p99 is evidence of
a physical GPU pass. For direct inspection, the sample accepts
`--perf-report path.json`, and the validator is
`python3 scripts/check_scene3d_frame_report.py path.json`.

**B7 remains not passed.** Owner-named reference hardware, native display,
measured budget, complete playthrough and remaining Gate B qualifications
are still required. The existing graphics replay now validates a fresh JSON
report as a schema smoke test on the hosted software renderer.
