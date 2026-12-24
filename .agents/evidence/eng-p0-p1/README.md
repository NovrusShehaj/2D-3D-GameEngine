# ENG-P0/P1 milestone evidence (2D Gate A candidate)

> The hosted-CI status below is historical (2026-12-14). The 2026-12-24
> follow-up candidate and its two green hosted runs are recorded in
> [`../audit-followups-2026-12-24/`](../audit-followups-2026-12-24/README.md).

Milestone 1 of [the audit roadmap](../../ENGINE_PRODUCTION_READINESS_AUDIT_AND_ROADMAP.md):
Phase 0–1 stabilization plus ENG-P2-001 and ENG-P3-001. Branch
`fix/eng-p0-p1-gate-a-recovery`; the Gate A record is in
[`docs/release.md`](../../../docs/release.md#release-gate-a-candidate-eng-p0p1).

## How this evidence was produced

`run-evidence.sh` exported the exact commit with `git archive` into a
fresh directory (no working-tree or ignored files), then ran every
configuration sequentially. Graphics ran on Mesa llvmpipe under Xvfb
(`LIBGL_ALWAYS_SOFTWARE=1`, X11). Each CTest run used `--repeat until-fail:2`
(every test twice) and JUnit output, and `scripts/ci_summary.py` gated it with
`--no-skips --min-tests 11` and the sanitizer log directory. Host and tool
versions: `environment.log`.

## Results

Main run: exact export of `d320fd6` (code-complete candidate), 2026-12-14,
Fedora 43 x86-64, GCC 15.3.1, Clang 21.1.8, CMake 3.31.11, Ninja 1.13.1,
GLFW 3.4, Mesa 25.3.6 llvmpipe under Xvfb, clang-format 18.1.8, actionlint
1.7.7. Every build used `ENGINE_WARNINGS_AS_ERRORS=ON`.

| Check | Result | Files |
| --- | --- | --- |
| GCC Debug: build, all 11 CTest registrations twice (unit + graphics) | 11/11 pass, 0 skipped; 140 engine test cases | `debug-*.log`, `debug.xml`, `debug-summary.json` |
| GCC Release (+ benchmarks) | First attempt 10/11: `graphics-window-lifecycle` could not open the Xvfb display after 2.6 s while a second `xvfb-run -a` (a packaging check started by hand) was competing for display numbers. The same binary passed 3/3 standalone runs and the full re-run passed 11/11 twice, 0 skipped. Both attempts are kept. | `release-*.log`, `release-rerun-*` |
| GCC ASan+UBSan (leak detection on, no suppressions) | 11/11 twice, no sanitizer log written | `sanitize-*` |
| Clang Debug | 11/11 twice | `clang-debug-*` |
| Clang ASan+UBSan | 11/11 twice, no sanitizer log written | `clang-sanitize-*` |
| Audio under ThreadSanitizer | GCC: this host has no `libtsan` runtime, so the TSan link failed (`audio-tsan.log`, environmental). Clang (bundled runtime): audio tests pass twice with `halt_on_error=1`. | `audio-tsan.log`, `audio-tsan-clang.log`, `audio-tsan-clang.xml` |
| Negative controls | `--intentional-failure` exits 1; an empty filter exits 3 | `negative-controls.log` |
| Install, relocate, installed-header seam check, external consumer | all exit 0 | `install-consumer.log` |
| Source archive built and unit-tested from a clean extract | exit 0 | `source-archive.log` |
| `package` preset (static C++ runtime), package and `--verify` | demo replays to victory from a fresh directory; `assets=0 voices=0 gpu=0 memory_backings=0 gpu_after_exit=0 orphaned_gpu=0` | `package-verify.log` |
| clang-format 18 gate; actionlint on the workflow | both exit 0 | `format-actionlint.log` |
| 30-minute simulated soak (fake platform) | 34 complete playthroughs, recorded hash every loop, stable counters, zero leaks | `soak-30min-simulated.log` |
| Benchmarks (orientation only, one unpinned run) | `benchmark-*.csv` | |

Final code commit `e8050e7` (later commits: packaging reproducibility and the
save read-back bound; everything after is documentation):

| Check | Result | Files |
| --- | --- | --- |
| GCC Debug, all 11 registrations twice | 11/11, 0 skipped | `final-debug-*` |
| GCC ASan+UBSan, all 11 twice | 11/11, no sanitizer log | `final-sanitize-*` |
| `package` preset packaged three times | identical archive bytes each time (`348a1b5f…fc99`); `--verify` passes with zero live and zero orphaned resources | `final-package.log` |
| 30-minute real-time soak of the packaged binary (60 fps limiter, looping demo, null audio, llvmpipe) | 30 wall-clock minutes (11:03:39–11:33:42 UTC), 107,515 frames, 34 complete playthroughs looped from the title, no crash; at exit assets, voices, GPU objects, memory backings, GL objects after exit and orphaned GL releases are all 0. The exit code was not captured (see the log note). | `soak-30min-realtime.log` |

Summary of `final-delta.log`: the diff from `d320fd6` and the results above.


## Audit probes

`audit-probes.log`: the three probe programs from the audit's §21, compiled
against the candidate's Release library. Before (main `1633047`) and after:

| Probe line | main | candidate | Finding |
| --- | --- | --- | --- |
| `alias= live=` (Clear, then new entity) | `1 1` | `0 0` | F02 |
| `bad scene accepted= count=` (`"entities": false`) | `1 0` | `0 1` (scene unchanged) | F03 |
| save `recovery= write= recoverable=` | `1 0 0` | `1 0 1` | F01 |
| move after landing on y = 0.1 | `initial penetration` | no exception | F05 |
| one-way diagonal `dx=` | `10` | `20` | F05 |
| `clip alias=` (copied state machine) | `1` | `0` | F06 |
| `frame=` (Update(1) then Update(10)) | `0` | `1` | F06 |
| `old alias=` (handle after Shutdown) | `1` | `0` | F06b |
| empty entity `round= count=` | `1 0` | `1 1` | F03 |
| zoomed centre | `320 180` | `640 360` | F07 |
| mutable handler `calls=` | `1` | `2` | F04 |

Each line is also an assertion in the test suites (see the commit messages for
the test names). The tests were checked to fail against the previous code for
F01, F05 (40 failures in the 10,000-landing sweep), F10 GL state (8), F11/F12
timing and focus replay, and F11 tap height.

## Issue #18 on a clean Fedora image

`fedora43-container.log`: `fedora:43` with `cmake gcc-c++ ninja-build glfw-devel
mesa-libGL-devel` and deliberately without `libstdc++-static`: the default
Release build with `-Werror` configures, builds and passes all unit tests; the
`package` preset fails at configure with the install hint; after installing the
archive it builds a static-runtime package. The CI `fedora` job repeats this.

## Not covered here

- Hosted CI on the candidate: the branch is pushed (PR #19), but run
  49332973500 (2026-12-14) was refused for billing before any job started, so
  the Windows and macOS build fixes are unverified and the two green hosted
  runs are still needed (`ci-status.log`, with the earlier run on `main` for
  comparison). The workflow's ten Linux jobs were run locally in containers
  instead, twice, and pass ([`local-ci/`](local-ci/README.md)).
- Physical GPU, audio device, controller, DPI and focus walkthroughs on real
  hardware; the reference-machine frame budget (A10, owner-named machine).
- Independent execution of the tutorial (A13).
- Windows and macOS packages.
