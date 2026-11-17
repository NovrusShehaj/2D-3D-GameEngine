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
| OpenWorld strict-budget fly-through | 1,201 frames; 390 loads, two rebases, all three LODs plus near/HLOD; peak 0.928506 ms, 10,363,896 nominal bytes; zero bodies/GPU resources after shutdown |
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
