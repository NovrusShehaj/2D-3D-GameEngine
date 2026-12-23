# P18–P19 implementation and verification

2026-11-16/17. Owner-requested combined branch
`feat/production-readiness-p18-p19-slice3d-devtools`, started from the P16–P17
branch (#13) with the final P12–P13 branch (#14) merged in, so it contains
P10–P17. Everything below was run on one Linux x86_64 workstation
(`environment.log`). Nothing here certifies Windows, macOS, hosted CI, a
reference machine, physical controllers, or audible output.

**Status:** P18 and P19 are implemented and pass every local automated check.
Both remain **PARTIALLY COMPLETE**, and **Release Gate B is NOT PASSED**: see
the roadmap §12.2 record (B1 Gate A, B7 reference machine/budget, B9
Windows/macOS packages, hosted CI, independent tutorial run, review/merge).

## What was built

- **P19 engine pieces (always built, no third-party code):** `Profiler`
  (`ENGINE_PROFILE_SCOPE`, Application loop instrumented), `Log::History`,
  `Log::ToString`/`WriteDefault`, `Render::GpuTimer`, `AssetManager::Reload` /
  `GetSourceFile`, `HotReloader`, `WatchShader`, `WatchScene`.
- **P19 optional overlay:** `GameEngine::DevUI` (`ENGINE_BUILD_DEVUI`, default
  OFF, `devui` presets, not installed) on Dear ImGui v1.91.9b pinned by commit
  and SHA-256: performance, log, scene inspector (edit + Save), hot reload,
  debug toggles. `scripts/check_no_imgui.py`. `samples/common/DevToolsHost.hpp`
  wires it into both samples and is a no-op without the option. ADR 0007.
- **P18 slice:** `samples/Scene3D` "Lantern Yard" and its `Scene3DCore`
  library; generated content; bundled autopilot recording; `Scene3DPlaythrough`;
  `scene3d-replay-graphics`; `scripts/package_sample.py`; `samples/Tutorial3D`
  and `docs/tutorial-3d.md`; docs, release notes, CHANGELOG, THIRD_PARTY; CI
  `scene3d` and `devui` job definitions. The P15 demo formerly named `Scene3D`
  is `RenderShowcase3D`.
- **Defects found and fixed along the way:** profiler time could be credited to
  the wrong scope when a scope spanned a frame boundary (frame-tagged scopes);
  DevUI capture queries returned false outside BeginFrame/EndFrame, and keyboard
  navigation captured gameplay keys while the overlay was open (navigation off);
  the test allocation probe's counters were not thread-safe (atomic now; found by
  TSan on the new threaded log test); packages carried Jolt's DWARF (stripped).

## Disclosures

- The level is authored as code (`tools/generate_assets.py`), audio is
  synthesized, and the character is the engine-authored P17 six-joint fixture.
- The demo recording and key script were produced by a scripted autopilot
  (`Scene3DPlaythrough --record`), not by a human player.
- `lantern-yard-demo.mp4`: the Release binary replaying the demo on Intel Mesa.
  The renderer averaged about 28 fps in the window the tiling WM chose
  (1242x1340); frames were re-timed to the 18.9 s of game time and the centred
  16:9 band was cropped and scaled to 1280x720.
- The real-time soak ran while the build/test matrix used the same machine, so
  its frame times are not a performance measurement; its purpose is stability.

## Validation

| Check | Result | Evidence |
| --- | --- | --- |
| Final-tree matrix (all eight configurations rebuilt and re-run after the last code change) | all green | `matrix-summary.log` |
| GCC Debug (`-Werror`) build and full CTest | 0 warnings; 20/20 | `debug-*.log` |
| GCC Release build and full CTest | 0 warnings; 20/20 | `release-*.log` |
| GCC ASan+UBSan full CTest (leaks on, X11) | 20/20, zero findings | `sanitize-*.log` |
| Clang Debug / Clang ASan+UBSan full CTest | 20/20 each, zero findings | `clang-*.log` |
| DevUI GCC / DevUI GCC ASan+UBSan / DevUI Clang full CTest | 23/23 each (adds `devui-headless`, `devui-render`, `devui-scene3d-inspector`), zero findings | `devui*.log` |
| TSan (`halt_on_error=1`): audio and engine tests incl. threaded log history | 2/2, zero findings | `tsan-*.log` |
| Graphics tests on Mesa llvmpipe (Release) | 10/10 incl. hot reload, 3D tutorial smoke, both slice replays | `llvmpipe-graphics-ctest.log` |
| Shipping build has no ImGui | `libEngine.a` (both variants), Release `Scene3D`, `Platformer2D`, `Tutorial3D`, `RenderShowcase3D`: clean; DevUI artefacts detected (positive control); packaged binaries clean | `no-imgui-check.log`, `package-verify.log` |
| Hot-reload round trip | unit tests; GL texture + shader reload with failure retention and no GL object growth; inspector edit → Save → file → reload → running game | `*-ctest.log` (`engine-tests`, `hot-reload-graphics`, `devui-scene3d-inspector`) |
| Scripted traversal | 1,136/1,136 ticks consume the recorded frames; 3 lanterns, gate, pause, victory; hash `08988ac32c9ef09a` at 30/60/144/1000 FPS, in the Debug/Release binaries and the package | `scene3d-playthrough`, `scene3d-replay-graphics`, `package-verify.log` |
| Saves | continue from the lantern-B checkpoint restores lanterns, gate, position on the platform; pause-menu SAVE AND QUIT writes a checksummed save | `scene3d-playthrough` |
| 30-minute soak | simulated: 95 playthroughs, stable counters, recorded hash each loop, zero leaks; real-time Release binary 04:39–05:09 UTC: 57,031 frames, 95 playthroughs, exit 0, zero leaks | `soak-30min-simulated.log`, `soak-30min-realtime.log` |
| Performance (not a reference machine) | Release demo, Intel UHD 620, WM-sized window. Vsync off, three runs: GPU p50 24.1–25.4 ms, p99 28.8–30.0 ms; CPU p50 2.2–2.5 ms, p99 3.4–4.0 ms; interval p99 29.3–30.6 ms; ≤61 draw calls. Vsync on: interval p50 16.8 ms (GPU-limited frames miss vsync). Every run reproduced the hash with zero leaks. Shadow maps at 1024 vs 2048 changed GPU time by ~1.5 ms: full-screen passes dominate. | `perf-summary.log`, `perf-*.csv.gz` |
| Package + fresh-directory verification (Linux) | both slices: no development files, no ImGui, no bundled libraries needed, demo to victory, zero leaks | `package-verify.log` |
| Install / installed headers / consumer / source archive | 66 installed headers (no DevUI) pass the seam check; relocated consumer builds and runs; source archive builds outside the repo, 10/10 unit tests | `install.log`, `installed-headers.log`, `consumer-*.log`, `source-*.log` |
| clang-format 18.1.8, actionlint, tutorial snippets (2 tutorials), generated content | pass | `format-check.log`, `actionlint.log`, `tutorial-snippets.log`, `generated-content-check.log` |
| Screens | gameplay contact sheet; DevUI over Lantern Yard and Lumen Leap | `screens-overview.png`, `devui-*.png` |

## Reproduction

Dependencies: GLFW 3.4 in `/tmp/p10-deps`, CMake 4.5.0 via mise, Jolt and Dear
ImGui sources via the documented offline overrides, clang-format 18.1.8.

```sh
cmake --preset debug -DCMAKE_PREFIX_PATH=/tmp/p10-deps -DENGINE_WARNINGS_AS_ERRORS=ON
cmake --build --preset debug
ctest --test-dir build/debug --output-on-failure --no-tests=error
cmake --preset devui -DCMAKE_PREFIX_PATH=/tmp/p10-deps -DENGINE_WARNINGS_AS_ERRORS=ON
cmake --build --preset devui && ctest --preset devui
build/release/Scene3DPlaythrough --soak-minutes 30
build/release/Scene3D --demo --loop --seconds 1800 --fps 60 --null-audio --check-resources
build/release/Scene3D --demo --exit-on-victory --check-resources --null-audio --uncapped --perf-csv perf.csv
python3 scripts/package_sample.py --sample scene3d --build-dir build/release --verify
python3 scripts/check_no_imgui.py build/release/libEngine.a build/release/Scene3D
python3 samples/Scene3D/tools/generate_assets.py                 # regenerate content
build/debug/Scene3DPlaythrough --record samples/Scene3D/assets/scene3d/demo.rec tests/scene3d/playthrough.keys
```

Sanitizer runs use `ASAN_OPTIONS=detect_leaks=1` and
`UBSAN_OPTIONS=halt_on_error=1:print_stacktrace=1`; graphics runs use an X11
session (`env -u WAYLAND_DISPLAY -u XDG_SESSION_TYPE`) to avoid the pre-existing
native-Wayland libdecor/GTK leak reports recorded in P10–P11. On this desktop,
vsync-on runs of a window that is not presented block in swap (also without
DevUI), so automated runs use `--uncapped` or `--fps`.

## Publication

Branch published (verified with `git ls-remote`, head `70fa7ef` at PR creation)
and [draft PR #15](https://github.com/NovrusShehaj/2D-3D-GameEngine/pull/15)
opened against the P16–P17 branch (#13). Hosted
[run 44024337691](https://github.com/NovrusShehaj/2D-3D-GameEngine/actions/runs/44024337691):
all 14 jobs (including the new `scene3d` and `devui` jobs) were refused within
3 s with "The job was not started because recent account payments have failed
or your spending limit needs to be increased" (`ci-status.log`). No hosted pass
is claimed.

## Open items

- Hosted CI (all jobs, including the new `scene3d` and `devui` jobs): blocked by
  Actions billing (B2).
- Gate A (B1); a named reference machine and the B7 budget (Q9); the slice is
  GPU-bound on integrated graphics at high resolution.
- Windows/macOS builds, packages and playthroughs (B9).
- Tutorial executed by someone other than the author; physical controller and
  audible checks; review and merge; version/tag decision by the owner.
