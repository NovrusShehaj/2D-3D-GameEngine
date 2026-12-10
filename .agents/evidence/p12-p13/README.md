# P12–P13 implementation and verification

2026-11-16. Owner-requested combined branch
`feat/production-readiness-p12-p13-gameplay-slice`, stacked on the unmerged
P10–P11 branch. Everything below was run on one Linux x86_64 workstation
(`environment.log`). Nothing here certifies Windows, macOS, hosted CI, physical
controllers, or audible output.

**Status:** P12 and P13 are implemented and pass every local automated check.
Both remain **PARTIALLY COMPLETE**, and **Release Gate A is NOT PASSED**: see the
roadmap §12.1 record for the per-item reasons (hosted CI, Windows/macOS, a
reference machine, independent tutorial execution, review and merge).

## What was built

- **P12 gameplay framework:** `ActionMap` / `ActionLatch` / `ActionRecording` /
  `InputNames`, `Application::ProcessInput`, `Animation::SpriteAnimator` and
  `AnimationStateMachine`, `Gameplay::GameStateStack`, `SaveData` / `SaveFile` /
  `WriteFileAtomic` / `DefaultSaveDirectory` / `CheckpointTracker`,
  `Gameplay::CameraFollow`, `UI::Canvas` / `UI::UIRenderer`,
  `Render2D::ParticleEmitter`. Decisions: ADR 0006.
- **P13 vertical slice:** `samples/Platformer2D` ("Lumen Leap") and its
  `PlatformerCore` library; generated content (`tools/generate_assets.py`);
  bundled demo recording; `PlatformerPlaythrough`; `scripts/package_platformer.py`;
  `samples/TutorialPlatformer`; getting-started, API overview, and tutorial docs
  with a snippet check; release notes; CI `platformer` job definition.
- **Engine defects found by the slice and fixed:** trigger enter events on
  zero-area edge touches and rays missing on collider seams (Physics2D);
  linear-only texture loading (new `AssetManager::SetTextureFilter`) and
  nearest-texture atlas bleed (1/64-texel UV inset); no controller bounce
  (`CharacterController::Launch`); no edge for a key re-pressed within one
  frame (ActionMap); replay end tick depending on frame timing (game stops
  ticking once quit is requested).

## Disclosures

- Levels are Tiled 1.10 JSON maps with embedded tilesets, generated from code
  layouts; they were not edited in the Tiled GUI.
- The demo recording and key script were produced by a scripted autopilot
  (`PlatformerPlaythrough --record`), not by a human player.
- Art, music, and effects are original and generated procedurally.
- The P14–P17 branches were built on this branch's work-in-progress commit
  `c85deba`. The formatting commit `7e82506` from that line was cherry-picked
  here (`cd7fd9e`) so both lines agree on those files.

## Validation

| Check | Result | Evidence |
| --- | --- | --- |
| GCC Debug: build (`-Werror`) and full CTest | 11/11 (104 engine cases incl. 19 gameplay; playthrough; tutorial; replay) | `debug-build.log`, `debug-ctest.log` |
| GCC Release (+benchmarks): build and full CTest | 11/11 | `release-build.log`, `release-ctest.log` |
| GCC ASan+UBSan full CTest (leak detection on, X11) | 11/11, zero ASan/UBSan/LSan findings (playthrough and real-binary replay included) | `sanitize-ctest.log` |
| Clang Debug full CTest | 11/11 | `clang-debug-ctest.log` |
| Clang ASan+UBSan full CTest | 11/11, zero findings | `clang-sanitize-ctest.log` |
| Audio TSan (`halt_on_error=1`) | 1/1, zero findings | `audio-tsan-ctest.log` |
| Graphics tests on Mesa llvmpipe (Release) | 5/5; replay hash matches, zero leaks | `llvmpipe-graphics-ctest.log` |
| Recorded-key playthrough through the fake platform | 3,125/3,125 ticks consume the recorded frames; both levels; hash `52398224607917ae` | `*-ctest.log` (`platformer-playthrough`) |
| Render-rate independence (30/60/144/1000 fps) | identical hash | same |
| Continue from the level-2 checkpoint save | level, checkpoint, position, coins, falls restored | same |
| Rebinding through menus + reload | Space no longer jumps, K does; binding file round-trips | same |
| Real binary replay to victory with `--check-resources` | 0 assets, voices, GPU objects, memory backings | `platformer-replay-graphics` in each CTest log |
| 30-minute soak | simulated: 34 playthroughs in 30 game-minutes, stable counters, recorded hash each loop, zero leaks; real-time (actual binary, 30 wall-clock minutes): 106,294 frames, 34 playthroughs, no crash, zero leaks at exit | `soak-30min-simulated.log`, `soak-30min-realtime.log` |
| Frame-time baselines (not a reference machine) | Release replay, Intel UHD 620 laptop (Mesa 26.2.5), window sized by the tiling window manager (1920x1080 requested). Vsync off, uncapped, five runs: frame-interval p50 0.44 ms, p99 4.17–4.26 ms, max 12.9–25.8 ms; CPU work p99 0.45–0.54 ms. Vsync on: p50 16.66 ms, p99 17.25 ms, max 18.7 ms. Every run reproduced the recorded hash with zero leaks. Raw CSVs kept for run 1 and the vsync run; all percentiles in `perf-summary.log` | `perf-*.csv`, `perf-summary.log` |
| Package + fresh-directory verification (Linux) | passed; no bundled libraries needed (static libstdc++/GLFW); hash and zero leaks | `package-verify.log`, `release-ldd.log` |
| Malformed content and user data | controlled exit with a logged cause; corrupt save/bindings recovered | `malformed-content.log` |
| Forced fatal diagnostics | file:line and stack trace, then abort | `forced-fatal.log` |
| Public headers standalone / installed headers / consumer / source archive | 54 headers standalone (build targets); installed-header seam check passes; relocated consumer builds and runs; source archive builds outside the repo and its unit tests pass | `installed-headers.log`, `consumer-*.log`, `source-*.log` |
| clang-format 18.1.8, actionlint, tutorial snippets, `git diff --check` | pass | `format-check.log`, `actionlint.log`, `tutorial-snippets.log`, `diff-check.log` |
| Gameplay recording | 52 s demo replay (Release, Intel Mesa, cropped to the 960x540 viewport) and an 8-frame contact sheet | `lumen-leap-demo.mp4`, `screens-*.png` |

## Reproduction

Dependencies: GLFW 3.4 built into `/tmp/p10-deps` (no system changes), CMake
4.5.0 via mise, clang-format 18.1.8 from a uv cache.

```sh
cmake --preset debug -DCMAKE_PREFIX_PATH=/tmp/p10-deps -DENGINE_WARNINGS_AS_ERRORS=ON
cmake --build --preset debug
XDG_SESSION_TYPE=x11 ctest --test-dir build/debug --output-on-failure --no-tests=error
build/debug/PlatformerPlaythrough --soak-minutes 30
build/release/Platformer2D --demo --exit-on-victory --check-resources --null-audio --uncapped --perf-csv perf.csv
python3 scripts/package_platformer.py --build-dir build/release --verify
python3 samples/Platformer2D/tools/generate_assets.py           # regenerate content
build/debug/PlatformerPlaythrough --record samples/Platformer2D/assets/platformer/demo.rec tests/platformer/playthrough.keys
```

Sanitizer runs use `ASAN_OPTIONS=detect_leaks=1` and
`UBSAN_OPTIONS=halt_on_error=1:print_stacktrace=1`; X11 sessions avoid the
pre-existing native-Wayland libdecor/GTK leak recorded in P10–P11.

## Publication

Branch published (verified with `git ls-remote`) and
[PR #14](https://github.com/NovrusShehaj/2D-3D-GameEngine/pull/14) opened against
the P10–P11 branch. Hosted run 43983804476: all 11 jobs (including the new
`platformer` job) were refused within 3–4 s with "The job was not started
because recent account payments have failed or your spending limit needs to be
increased" (`ci-status.log`). GitGuardian passed. No hosted pass is claimed.

## Open items

- Hosted CI (all jobs, including the new `platformer` job) — blocked by Actions
  billing (B2).
- Windows/macOS builds, packages, and the fake-platform playthrough on those
  OSes.
- A named reference machine for the A10 frame-time budget (Q9).
- Tutorial executed verbatim by someone other than the author (A13).
- Physical controller and audible checks; review and merge; version/tag
  decision by the owner.
