# P16–P17: 3D physics and skeletal animation evidence

2026-11-16. Owner-requested combined branch
`feat/production-readiness-p16-p17-physics-animation`, based on P14–P15
`fa2fb03`. Implementation and local acceptance are complete. Overall roadmap
status is **PARTIALLY COMPLETE**: Gate A, predecessor P14 acceptance/merge,
hosted supported-OS/driver execution and review/cooling/merge remain open.
The PR is stacked on the existing published P14–P15 branch; its diff contains
only these phases. No release tag or production-ready claim is made.

## Delivered

P16: Jolt 5.6.0 behind an engine-owned Pimpl, default allocator/temporary
allocator/Jolt jobs; rigid shapes, static/kinematic/dynamic bodies, collision
layers, fixed/distance/hinge constraints, opt-in CCD, ray/convex casts and overlap
queries, virtual capsule characters, fixed-step root scene sync/interpolation,
collider debug lines; miniaudio spatial voices, listener and attenuation.

P17: bounded glTF skeleton/skin/inverse-bind/weight/TRS clip import;
STEP/LINEAR/CUBICSPLINE and quaternion sampling; crossfades, 1D and explicit
triangle 2D blend spaces; parameter/exit-time state machine, buffered named
events and optional translation root motion. GL 3.3 texture-buffer palettes
retain instancing, animated conservative bounds and skinning in shadow passes.
PhysicsAnimation3D combines the new systems; its crowd/root-motion modes and
resource teardown are exercised. APIs, ownership, bounds and exclusions are in
`docs/physics-animation3d.md` and ADR 0005.

## Validation

| Check | Result | Raw evidence |
| --- | --- | --- |
| GCC Debug / Release full CTest | 14/14 each, no skips | `debug-ctest.log`, `release-ctest.log` |
| Clang Debug full CTest | 14/14, no skips | `clang-debug-ctest.log` |
| GCC / Clang ASan+UBSan full CTest | 14/14 each, leaks enabled, no suppressions | `sanitize-ctest.log`, `clang-sanitize-ctest.log`, detailed logs |
| Final affected tests, all five configurations | 7/7 each | `*-recheck.log` |
| 3D rigid/character deterministic replay | bit-identical float traces at 30/60/144/irregular uncapped render schedules, 60 Hz simulation | `p16-physics-final.log`, Physics3DTests |
| Stack / CCD | ten-box stack, 1200 steps/replay; 500 m/s 0.2 m projectile against 0.02 m wall | Physics3DTests, sanitizer detailed logs |
| Character stairs/slopes/platform | walkable slope climbed; steep slope blocked at x=1.32268; moving platform carries x=1.2 | `p16-physics-final.log` |
| Constraints/layers/shapes/queries/interpolation/scene sync/debug/shutdown | pass, including character query handles and stale IDs | Physics3DTests |
| Known pose / state transitions / blending / loop events / root motion | pass | `p17-animation-final.log`, Animation3DTests |
| Sampled poses, GPU versus CPU-deformed geometry | four poses; mean RGBA byte error **0** each (limit <0.5), blended vertex weights included | `p17-images-final.log`, pose PPMs |
| Crowd reference | submitted/visible/skinned **100**, main mesh draws **1**, triangles **7200** | `p17-images-final.log`, `p17-crowd.png` |
| Resource accounting | GPU returns to zero; integrated sample body/character/constraint/voice/asset/GPU counts zero | image/sample logs |
| Malformed skins/animation | eight new fixtures plus inherited glTF corpus; ASan+UBSan clean | Animation3DTests, sanitizer detailed logs, fixture checksums |
| Spatial audio | pan channels reverse; near/far energy ratio 0.0500123; invalid settings reject | `p16-audio-final.log`, AudioTests |
| Audio TSan concurrent spatial/listener/mixer control | 1/1 pass, no findings | `p16-tsan-ctest.log` |
| Extracted source archive | fresh full build; six physics/animation/audio/render tests pass | `p16-source-*.log` |
| Relocated static package consumer | links/executes Jolt-backed world, skeletal pose, renderer/import, 2D physics and audio | `p16-consumer-final-*.log`, export check |
| Public headers / installed seams | 62 headers compile independently, no installed private test seams | `p16-public-headers.log`, `p16-headers.log` |
| Pinned clang-format 18.1.8 / actionlint 1.7.12 / authored diff check | pass | corresponding logs (empty on success) |
| Integrated sample | 180-frame scripted walk; 60-frame crowd and root-motion runs; zero resources at shutdown | sample logs, `p16-demo.mp4`, PNG previews |

The Debug/Release/Clang Debug full suites preceded the final palette validation,
blended-influence image case and additional malformed fixtures; focused 7/7
rechecks cover those final changes in every configuration. Both full sanitizer
suites also ran on the final runtime/test code. Subsequent changes are docs and
evidence only. Two earlier full sanitizer attempts ended with signal 143 during
the inherited 2D playthrough without a sanitizer report; the completed 14/14
reruns above supersede those interrupted attempts. An image recheck initially
overlapped its linker and could not start; it passed after the build completed.

The sampled-pose oracle independently deforms vertices on the CPU using sampled
matrices; it is not an independent glTF importer. Analytic pose tests separately
check keys, hierarchy and inverse-bind identities. The simple humanoid and all
new malformed fixtures are engine-authored MIT assets, regenerated by
`scripts/generate_animation3d_fixture.py`, with SHA256SUMS. Morph/IK/retargeting,
compression/additive animation, vehicles, cloth and destruction remain excluded.

## Performance and environment

Local Linux x86_64, Intel i7-8665U; GCC 16.2.1, Clang 23.1.3, CMake 4.5.0.
X11 session override, `LIBGL_ALWAYS_SOFTWARE=1`; detailed full sanitizer logs
report llvmpipe (LLVM 23.1.3, 256 bits), OpenGL 4.6 core Mesa 26.2.5-arch1.1.
The engine/sample request the existing GL 3.3 feature baseline. This is local
software-renderer evidence, not a physical-driver or hosted-OS certification.

`p16-physics-benchmark-final.csv`: 1000 dynamic boxes, 300 fixed steps, default two
Jolt workers, **448780 microseconds total**, about **1.496 ms/step**. Setup is
excluded; body snapshots are included. The earlier concurrent-build run is
retained as `p16-physics-benchmark.csv` (1663080 microseconds). These measurements
have no pass/fail frame budget and are not cross-runner comparisons.
The 100-character 640x480 render plus readback measured **8.60787 ms** in the
retained image run; it includes synchronization and is not pure GPU time. Counts
are asserted; performance is recorded pending Q9. CI now records the same
1000-body CSV, but no CI-runner result is claimed until that job executes.

## Reproduce

Install the documented GLFW/OpenGL/compiler tools. Configure each of `debug`,
`release`, `sanitize`, `clang-debug`, `clang-sanitize` with
`-DENGINE_WARNINGS_AS_ERRORS=ON`. Builds here used the hash-verified Jolt archive
through `-DFETCHCONTENT_SOURCE_DIR_JOLT=/tmp/p16-jolt`; normal builds fetch the
same pin automatically. This path is a local dependency source, not a required
consumer path. See `third_party/jolt/README.md` for offline verification.

```
cmake --build --preset debug --parallel 2
LIBGL_ALWAYS_SOFTWARE=1 ctest --test-dir build/debug --output-on-failure --no-tests=error
# Repeat full suite for all compiler/sanitizer presets; sanitizers:
ASAN_OPTIONS=detect_leaks=1 UBSAN_OPTIONS=halt_on_error=1 LIBGL_ALWAYS_SOFTWARE=1 \
  ctest --test-dir build/sanitize --output-on-failure --no-tests=error
# Focused final recheck (each preset):
ctest --test-dir build/debug -R 'animation3d|physics3d|render3d|audio|^engine-tests$' --output-on-failure
cmake -S . -B build/tsan -DENGINE_ENABLE_TSAN=ON -DENGINE_BUILD_SANDBOX=OFF
cmake --build build/tsan --target AudioTests --parallel 2
TSAN_OPTIONS=halt_on_error=1 ctest --test-dir build/tsan -L audio --output-on-failure
build/release/Physics3DTests --benchmark
build/debug/PhysicsAnimation3D --frames 180 --capture /tmp/p16-frames --null-audio
build/debug/PhysicsAnimation3D --crowd --frames 60 --null-audio
build/debug/PhysicsAnimation3D --root-motion --frames 60 --null-audio
```

Use a working display or Mesa under Xvfb. Headless skips are not acceptance.
Sanitizer processes need process-inspection permissions for leak checks. All
new Jolt source, engine adapters and decode/import paths are instrumented, not
replaced with mocks. Miniaudio's null device uses the real mixer.

## Remaining gates

Gate A is not passed and P14–P15 is an unmerged draft dependency. Supported-OS
hosted jobs, physical spatial-audio listening, review/cooling period and merge
remain unverified. No existing phase is retrospectively declared complete.
Branch is published with [draft PR #13](https://github.com/NovrusShehaj/2D-3D-GameEngine/pull/13),
stacked on [P14–P15 PR #12](https://github.com/NovrusShehaj/2D-3D-GameEngine/pull/12).
The local phase delta starts at fa2fb03. The dependency pin is isolated in commit
307f7c8; runtime/tests/docs/evidence are in e6bf7c7. Follow-up commits only record
publication and verification metadata.

The whitespace gate applies to authored files, using
`git diff fa2fb03 --check -- . ":!.agents/evidence/**"`. Captured raw test logs
retain their original trailing blank lines and are excluded from that whitespace
check; diagnostic bytes are preserved.

Hosted [workflow run 75](https://github.com/NovrusShehaj/2D-3D-GameEngine/actions/runs/43967707877)
for e6bf7c7 completed with failure. All eleven jobs report failure with null steps
and logs_url in the connector response. `hosted-workflow-audit.json` preserves
that response. The connector did not expose the underlying diagnostic. This
matches the earlier pattern recorded by P14–P15, but no specific billing or
infrastructure cause is inferred from absent logs. No hosted pass is claimed;
local green results remain distinct from this unresolved delivery gate.
