# P14–P15: 3D rendering and lighting evidence

2026-11-16. Branch `feat/production-readiness-p14-p15-render3d-lighting`, based on
the existing, unfinished P12–P13 snapshot `c85deba`. The owner requested both
phases on a separate combined branch. Local implementation and verification
are complete; **overall phases remain PARTIALLY COMPLETE** pending Gate A,
hosted supported-OS execution and review/merge. No production-ready claim or
release tag is made.

## Delivered

P14: Vec3/quaternion/matrix math, Camera3D, indexed Mesh/Model GPU ownership;
bounded cgltf glTF/GLB import of meshes, materials, PNG/JPEG textures, sparse
vertex/index data, default-scene nodes and hierarchy; metallic-roughness
GGX/Smith/Schlick direct PBR with directional/point lights; linear/HDR RGBA16F
targets and ACES-fit/sRGB output; mipmaps and optional clamped anisotropy;
scene Transform3D/Hierarchy and v2 serialization with unchanged v1 2D output.

P15: three sun shadow cascades, four shadowable spotlights, texel snapping and
receiver-plane-corrected 3x3 PCF; skybox, cosine irradiance, GGX roughness mips
and split-sum IBL; bloom, FXAA, lift/gamma/gain/saturation grading; frustum AABBs
and spheres, static instancing, conservative transformed bounds; asynchronous
four-slot timestamp ring with frame-correlated statistics.

All GPU objects, including timer queries, participate in live counters. A GL
state guard allows 2D/3D passes to coexist. The integrated Scene3D sample uses
import, scene hierarchy, directional/point/spot lights, shadows, post and stats.

## Verification

| Check | Result | Evidence |
| --- | --- | --- |
| GCC Debug / Release full suite | 11/11 each | `debug-ctest.log`, `release-ctest.log` |
| GCC ASan+UBSan full suite | 11/11, leaks enabled | `sanitize-ctest.log` |
| Clang Debug / ASan+UBSan full suite | 11/11 each, leaks enabled | `clang-debug-ctest.log`, `clang-sanitize-ctest.log` |
| Final core/import/image recheck, all five configs | 3/3 each after callback containment/extra sparse/embedded fixtures | `*-final-ctest.log` |
| Independent CPU reference comparisons | metal 0.00209, dielectric 0.00140, mixed 0.00278 mean RGBA error /255 | `images-debug.log`; CPU generator and committed PPMs |
| Khronos textured metal/roughness grid and shadow/post goldens | within tolerance on Mesa | `images-debug.log`, `tests/render3d/references/` |
| Culling / actual instancing draw path | 3 submitted, 2 visible, 1 culled, 1 draw / 2 instances; unbatched=2 draws | `images-debug.log`, Render3DTests |
| Directional acne outside projected footprint | 0 pixels (limit 10, 3-pixel border) | `images-debug.log` |
| Spot shadow | 58 detected darkened pixels (minimum 20) | `images-debug.log` |
| Alpha mask, transparent ordering, depth, sRGB/top-left texture, IBL changes, post toggles, GL state | pass | Render3DTests |
| GPU resources including queries after all models/renderer | return to baseline | `images-debug.log`, Render3DTests |
| Import corpus | path escape, overflow, alignment/stride/range, cycles, singular nodes, invalid materials, GLB mutations/truncations; ASan/UBSan clean | ImportTests in sanitizer logs |
| Valid imports | standard GLB/external-buffer model, sparse vertices/indices, data-URI and embedded GLB PNG | ImportTests final logs |
| Audio TSan regression | 1/1 | `audio-tsan.log` |
| Public headers / installed seams | 59 standalone headers, no installed test seams | `public-headers.log`, `installed-headers.log` |
| Relocated package consumer | links/executes camera/frustum/cascades/glTF, audio and physics | `consumer-*.log` |
| Extracted source distribution | importer + real-context images, 2/2 | `source-ctest.log`, `source-build.log` |
| Warnings as errors | all five builds and final rechecks clean | `*-build.log` |
| Pinned format 18.1.8 / actionlint / authored diff / checksums | pass | `format-check.log`, `actionlint.log`, `diff-check.log`, source SHA256SUMS |
| Integrated samples | scripted 180-frame scene + textured spheres | `sample.log`, `spheres-sample.log`, `scene3d.mp4`, PNG previews |

Full suites ran after implementation; final focused rechecks include the last
C-file-callback exception guard and added embedded PNG/sparse-index fixtures.
Those final changes do not alter 2D gameplay behavior. Inherited P12–P13 files
needed formatting to pass the existing gate; that formatting-only change is
isolated in its own commit.

Three cube references are independent standard-library ray-traced oracles.
Other images are reviewed renderer regression captures; they are not independent
BRDF proofs. Exact tolerances, source provenance, model credits/licences and
regeneration policy are in `tests/render3d/references/README.md` and
`tests/assets/gltf/README.md`. Shader lighting/post equations and importer limits
are documented in ADR 0004 and `docs/render3d.md`.

## Reproduction

CMake 4.5.0, GCC/Clang versions in `environment.log`, GLFW 3.4 development prefix
`/tmp/p10-deps`. Configure presets with `-DCMAKE_PREFIX_PATH=/tmp/p10-deps`
and `-DENGINE_WARNINGS_AS_ERRORS=ON`; build and run `ctest --test-dir build/<preset>`.
`MAKEFLAGS=--jobserver-style=pipe` avoids temporary FIFO collisions in isolated
shell namespaces. Real-context runs use `XDG_SESSION_TYPE=x11` and
`LIBGL_ALWAYS_SOFTWARE=1`; sanitizer runs additionally use
`ASAN_OPTIONS=detect_leaks=1 UBSAN_OPTIONS=halt_on_error=1`. They execute with
needed display/process access; restricted LeakSanitizer process inspection is
not treated as a passed test. No sanitizer suppression or disabled instrumentation.

Focused final recheck: `ctest --test-dir build/<preset> -R '^(engine-tests|render3d-.*)$'`.
Source archive: `scripts/source_archive.py`, extract outside the checkout,
configure with `ENGINE_BUILD_SANDBOX=OFF`, build the two 3D test targets, then
run `ctest -L render3d`. The consumer uses a relocated install and explicitly
executes the new CPU APIs. Image tests skip without a display; skipped graphics
checks are not acceptance. CI adds a dedicated instrumented Mesa/Xvfb 3D job.

Sample recording: `Scene3D --frames 180 --capture /tmp/frames`, encoded at 60 FPS
from internal framebuffer readbacks. This is a review recording, not a claim of
60 FPS rendering on this software renderer. Sample frame statistics are local
observations under concurrent build load, not performance budgets.

## Remaining gates and design limits

- Gate A/P13 is explicitly not passed. Earlier local work is preserved, not
  marked complete by this task. The branch is based on that snapshot. Draft PR #12 targets main and identifies
  the earlier unmerged ancestry; its scoped comparison starts at c85deba.
- Hosted CI/compiler/OS jobs and Windows/macOS drivers remain unverified until
  actual jobs execute. Historical billing/runner blocker B2/Q2 is not repaired.
- Review/self-review cooling period and merge remain open. No merge or tag.
- Static triangle meshes only; skinning/morph animation is P17. Unsupported
  required extensions/compression/primitive types fail clearly. Two UV sets,
  <=8 points, <=4 spots, fixed baseline IBL bake quality, and bounded cascades
  are documented API limits, not hidden partial fallbacks.
- Shadow bias bounds apply to the reference settings/scenes. No claim of zero
  artifacts at every scale, caster distance or driver; no GI/SSR/occlusion work.

## Publication and hosted audit

The requested branch is published and [draft PR #12](https://github.com/NovrusShehaj/2D-3D-GameEngine/pull/12)
is open against main. Review the [P14–P15-only comparison](https://github.com/NovrusShehaj/2D-3D-GameEngine/compare/c85deba...feat/production-readiness-p14-p15-render3d-lighting)
until prerequisites are separately completed. Automatic approval review rejected
publishing the separate P12–P13 base branch because it was unrequested; that
branch was left local. Only the authorized P14–P15 branch was published.

Hosted [run 72](https://github.com/NovrusShehaj/2D-3D-GameEngine/actions/runs/43956483716)
reports all eleven jobs failed with no returned steps/logs, including the new
3D sanitizer job. The connector does not expose the diagnostic reason; historical
billing/runner issue B2/Q2 is not resolved here. No hosted pass is claimed.
See `ci-status.log`. Follow-up notice/documentation commits do not change tested
runtime code. Licence whitespace was normalized for the diff gate and fixture
checksums updated; model/buffer/image bytes remain the pinned upstream originals.

The authored diff gate excludes unmodified third_party sources. cgltf retains
one upstream whitespace-only line; its pinned bytes/checksum are unchanged.
