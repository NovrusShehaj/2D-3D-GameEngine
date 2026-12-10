# P10–P11 implementation and verification

2026-11-16. Combined branch requested by the owner:
`feat/production-readiness-p10-p11-physics-audio`.

Implementation and local automated acceptance are complete. Overall phases are
**PARTIALLY COMPLETE** until hosted execution, per-OS manual audible checks and
review/merge requirements are satisfied. No Windows/macOS or physical audible
result is claimed. See the roadmap phase records for publication links.

## Implemented

- Swept AABB/tile-grid world, spatial hash, bidirectional layers/masks, stable
  IDs, overlap/ray/box queries, buffered enter/exit including fast pass-through.
- Kinematic controller with exact grounding, one-way/drop-through and moving
  platform carry, coyote time, jump buffering, variable height, tunable defaults.
- ADR 0002: slopes deferred; Box2D deferred until rigid bodies are needed.
- Collider debug visualization and a real Application/input/render/physics/audio
  sample, `PhysicsAudio2D`, with scripted input and framebuffer recording.
- miniaudio 0.11.23 and Vorbis behind Audio/, asset-cache WAV/OGG/MP3 loaders,
  one-shot/loop playback, compressed-memory incremental music, buses, focus
  pause preserving per-voice pause state, explicit null mixer, counted teardown.
- ADR 0003: ownership, threading, 64 MiB compressed-source bound and latency.
- Instrumented TSan job and Release physics-baseline artifact in CI.
- Integration fix: Application no longer resets viewport outside RenderDevice,
  preserving camera letterboxing on later frames. Fake-loop regression added.
- TSan found an upstream Vorbis CRC-table race during concurrent decoder open
  and loop/seek. An equivalent immutable table fixes the race; the regression
  continues creating/stopping voices during mixing. No TSan suppression.

## Validation

| Check | Result | Evidence |
| --- | --- | --- |
| GCC Debug / Release full CTest | 7/7 each | `debug-ctest.log`, `release-ctest.log` |
| GCC ASan+UBSan full CTest | 7/7; leak detection enabled | `sanitize-x11-ctest.log` |
| Clang Debug / ASan+UBSan full CTest | 7/7 each; leak detection enabled | `clang-debug-ctest.log`, `clang-sanitize-ctest.log` |
| Audio TSan | 1/1; halt_on_error=1; instrumented library and decoders | `audio-tsan-ctest.log` |
| 10,000 resting steps | no jitter/sinking | Physics2DTests in each suite |
| Tile seams, thin wall, one-way below/above, moving carry | pass | Physics2DTests |
| Render-rate replay | byte-identical traces at 30/60/144/1,000 FPS schedules, 10,000 simulation ticks each | Physics2DTests |
| Coyote, buffer, release, zero-grace tuning | pass | Physics2DTests |
| Decode, buses, focus, pause, loop, one-shot, stale voices, shutdown playing | pass for WAV/OGG/MP3 | AudioTests |
| Malformed corpus | empty/random 0–63 bytes and truncated headers for all codecs; ASan/UBSan clean | AudioTests |
| Public header independence and installed seams | 44 headers; no test symbols | `public-headers.log`, `installed-headers.log` |
| Installed consumer | links and executes physics plus null audio | `consumer-build.log`, `consumer-run.log` |
| Source archive | extracted outside repo, library builds with tests/sandbox disabled | `source-config.log`, `source-build.log` |
| clang-format 18 / actionlint / diff | pass | `format-check.log`, `actionlint.log`, `diff-check.log` |
| Sample | scripted 180-frame run, null audio; cropped virtual-camera recording | `demo.log`, `physics-audio-demo.mp4`, `physics-audio-demo.png` |
| 1,000 moving boxes / 600 ticks | five local Release samples, baseline only | `physics2d-benchmark-*.csv` |

The replay schedules are deterministic drivers of the same fixed simulation,
not measurements of physical monitor refresh; 1,000 FPS represents the high-rate
uncapped case. Benchmark boxes are caller-driven kinematic movers, not an
impulse/stacking rigid-body workload. Baselines here are local, not hosted CI.

## Reproduction and environment

CMake 4.5.0, GCC 16.2.1, Clang (see `environment.log`). Missing GLFW development
files were supplied by a local GLFW 3.4 build installed into `/tmp/p10-deps`;
no system package/configuration changes. Configure presets with
`-DCMAKE_PREFIX_PATH=/tmp/p10-deps -DENGINE_WARNINGS_AS_ERRORS=ON`.
Build each preset; run `ctest --preset debug`, `ctest --preset release`, and
`ctest --preset sanitize`. Clang uses `ctest --test-dir build/clang-debug` or
`build/clang-sanitize`. Sanitizer runs use `ASAN_OPTIONS=detect_leaks=1` and
`UBSAN_OPTIONS=halt_on_error=1`. X11 runs additionally set `XDG_SESSION_TYPE=x11`.

The initial native Wayland graphics sanitizer run detected process-global leaks
in libdecor/GTK, outside the changed subsystems; that failure is retained as
`sanitize-wayland-ctest.log`. The full X11 matrix passes with leak detection
still enabled and no suppressions. Native Wayland leak verification remains
open. Sandbox-restricted LeakSanitizer also could not inspect processes, so final
sanitizer/display runs executed with the required environment access.

TSan: configure `build/tsan` with `-DENGINE_ENABLE_TSAN=ON`, build `AudioTests`,
then `TSAN_OPTIONS=halt_on_error=1 ctest --test-dir build/tsan -L audio --output-on-failure`.
Format: `python3 scripts/format.py --check <clang-format-18.1.8>`.
Sample: `build/debug/PhysicsAudio2D --null-audio --frames 180 --capture /tmp/frames`.
The video omits startup resize frames and crops the camera's 640x360 viewport.
The default interactive sample uses the real output device for manual checks.

## Remaining acceptance/delivery work

- Execute the hosted compiler/OS and audio TSan jobs; resolve the pre-existing
  Actions billing/runner issue if still present. Record CI-runner benchmark.
- Record actual audible focus/playback/shutdown checks on Linux, Windows and
  macOS using `docs/physics-audio.md`'s checklist. Null mixing is not an audible
  check, and generated fixture playback is not certified by a human here.
- Review/self-review cooling period and merge. No merge is performed here.
- Native Wayland libdecor/GTK leak follow-up (X11 sanitizer coverage is green).

Documented design boundaries: no slopes, impulses/joints/rigid-body stacking,
multi-rider platform crush/push policy, disk-backed streaming above 64 MiB, DSP
or 3D spatialization. The first three physics choices are explained by ADR 0002;
streaming is incremental decoding from compressed asset memory (ADR 0003).

## Publication audit

Branch publication verified with `git ls-remote`; [PR #11](https://github.com/NovrusShehaj/2D-3D-GameEngine/pull/11)
is open. Hosted [run 70](https://github.com/NovrusShehaj/2D-3D-GameEngine/actions/runs/43937158062)
reports all ten jobs failed without returned steps/logs, including audio TSan.
The connector did not expose the underlying diagnostic; the pre-existing
billing/runner blocker remains unresolved. See `ci-status.log`; no hosted pass
or merge is claimed. Final follow-up commits change documentation/evidence only.
