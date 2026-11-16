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
