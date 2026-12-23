# 3D rendering, import and visibility

Build normally with CMake. New headers live in `Engine/Render3D/`; the public API
uses engine-owned math and CPU payloads only. See ADR 0004 for decisions, exact
limits and exclusions. The current roadmap still has open Gate A/hosted OS checks.

## Loading and rendering

```cpp
Engine::Assets::AssetManager assets(nullptr, "tests/assets/gltf");
Engine::Render3D::ModelData data;
std::string error;
if (!Engine::Render3D::GltfLoader::Load(
        assets, "BoxVertexColors/BoxVertexColors.glb", data, error)) {
    throw std::runtime_error(error);
}
// After creating an engine Window/OpenGL context on this thread:
Engine::Render3D::Model model(data);
Engine::Render3D::Renderer3D renderer(640, 360);
Engine::Render3D::Camera3D camera;
camera.position = {2, 1.5f, 3};
camera.target = {.5f, .5f, .5f};
camera.aspect = 640.0f / 360.0f;
auto statistics = renderer.Render(camera, model.Instances());
renderer.Present(framebufferWidth, framebufferHeight);
```

The CPU importer needs no GL context and leaves existing output unchanged on
failure. It returns false and a diagnostic for rejected paths, parse errors,
unsupported content and resource limits. ModelData owns all decoded data and
contains meshes/materials/images, parent links, local node matrices and default
scene roots. `WorldTransform` validates ancestry. GPU Model owns uploaded
meshes/textures and may outlive the CPU data. `GetBounds` accounts for active
node transforms. `Instances(root)` expands active nodes into draw items and
applies a caller root matrix. Reusing draw items shares geometry and permits
instancing; all Model pointers must remain alive during Render.

A Mesh supports indexed triangles, with positions, normals, two UV sets and
linear RGBA vertex colour. The importer triangulates triangle strips/fans and
generates missing normals; see ADR 0004 for feature/extension limits. Images are
PNG/JPEG or embedded equivalents, loaded through the existing decoder. Materials
carry base/emissive colour, metalness, roughness, normal scale, AO strength,
alpha mode/cutoff, double-sided flag and five independent texture views.
UV transforms and glTF samplers are retained. Texture images shared between
sRGB colour and linear data slots get appropriately distinct GPU storage.

`Camera3D` is right-handed, Y-up, looks from position toward target, takes radians
for verticalFov, and uses positive near/far distances. Set aspect to the rendering
target, independently of window DPI. CPU `Frustum` supports conservative AABBs
and spheres. Invalid projection parameters, singular/non-affine draw transforms,
invalid GPU model data, light counts/settings or target sizes throw exceptions.
Shader/framebuffer/GL failures throw a diagnostic; RAII releases partial GPU
construction. Destroy all GPU resources before the Window/context.

All rendering and GPU object lifecycle run on one context-owning thread. Import
shares AssetManager's main-thread contract. Render writes an owned offscreen
framebuffer; Present blits the result to the default framebuffer. ReadPixels
returns bottom-up RGBA8 and synchronizes for readback. Resize allocates replacement
targets before releasing the previous ones; maximum area is 16 million pixels,
with dimensions <=8192. Present accepts the actual framebuffer dimensions.
A pass restores bindings, viewport and GL states it changes so 2D rendering can
follow it. CPU ModelData and math have no global state.

Resource construction is streaming-friendly (P25): `Mesh` and untextured `Model`
construction restore only the vertex-array and array-buffer bindings they change
and issue no `glGetError` or other query that would make Mesa's threaded
dispatch (glthread, on by default) wait for the driver thread. Such waits
produced streaming frames above 2 ms with under 1 ms of main-thread CPU.
Their GL errors are reported by the next
`Render`. Textured models still save/restore the full state and check errors at
once; extension support is queried once per process.

## Lighting, environment and shadows

`Lighting` holds one sun, up to eight point lights and four spots. Directions
point along light travel. Point/spot intensity uses inverse-square attenuation
with a smooth finite range. Spot angles are inner/outer half angles in radians;
outer must exceed inner and remain <1.55. The `shadow` flag selects shadowed
spots. Colours and intensities are linear; no sRGB transfer is applied to lights.

`SetEnvironment(faceSize, radiance)` accepts six consecutive square faces of
linear RGB float values, in +X/-X/+Y/-Y/+Z/-Z order, OpenGL cube orientation.
The caller provides decoded HDR radiance from its asset pipeline. Convolution builds both
diffuse and specular IBL plus a BRDF LUT. A small procedural/default radiance
cube makes the sample self-contained. `skybox` only toggles background rendering;
`Lighting::ambientIntensity` controls IBL independently. A black cube produces
zero environment lighting; nonzero maps are tested to change surface illumination.

The default sun uses three shadow cascades with split lambda 0.6, resolution
1024, constant bias 0.0005 and slope bias 0.002. Limits are 64–4096 px. PCF is
3x3, with a receiver-plane depth gradient, slope allowance for half a texel,
and ten world units of caster extrusion beyond each fitted receiver slice.
Choose camera far range to match visible gameplay. Objects outside the fitted
cascade/caster volume cannot cast into it; split transitions can change filter
resolution. Spotlight maps use near=0.05 and far=light.range.

Reference-scene acceptance uses 512px maps, camera far=30, the above biases,
<=10 dark pixels outside the expected directional shadow footprint with a
3-pixel PCF border, and >=20 detected spotlight-shadow pixels (58 observed).
The directional reference observed zero outside-footprint acne pixels. Images
are retained and reviewed for attached contact shadows/peter-panning; those
bounds apply to these scenes and settings, not arbitrary scale/distance.

## Post processing and statistics

HDR RGBA16F lighting is followed by optional thresholded bloom (six separable
blur passes), exposure and ACES-fit tone mapping, linear lift/gamma/gain and
saturation grading, one piecewise sRGB transfer, and optional FXAA. Gamma grading
components must be positive. RenderSettings exposes the toggles and factors;
zero saturation produces grey before the output transfer. This pipeline does
not include shadows beyond P15, deferred lighting, GI, SSR or occlusion culling.

Culling tests transformed mesh bounds before batching. `instancing=false` makes
visible opaque instances issue individual draws for comparison. Alpha blending
sorts per instance and never combines different depths in one instanced batch.
Blended surfaces do not cast opaque shadows; alpha masks do.

FrameStatistics reports frameIndex; submitted/visible/culled counts; main mesh,
shadow and post/sky draw counts; visible mesh instances/triangles; CPU submission
milliseconds; and asynchronous GPU milliseconds plus gpuSampleFrameIndex.
`gpuTimeAvailable=false` is expected initially. The four-slot timestamp ring
polls availability and skips a new sample rather than blocking when full. A GPU
sample belongs to the identified older frame. Resizing or ReadPixels can stall;
GPU timing does not include precomputed environment generation or presentation.

## Scene compatibility

`Transform3D` stores position/quaternion/scale. `Scene::SetParent` rejects stale
parents and cycles; destroying a parent detaches its children. `GetWorldTransform`
composes ancestors and detects invalid links. The renderer accepts this result
as Model::Instances' root matrix. Direct component access still permits edits;
invalid hierarchy state is rejected when traversed/serialized.

Scene JSON v1 remains readable, and 2D-only output remains byte-compatible v1.
Scenes containing Transform3D or Hierarchy emit v2, with ten transform values
and an index into the serialized entity array for each parent (-1 for roots).
Load accepts v1/v2 and rejects newer versions. Cycles, invalid parent indices,
zero scales and nonfinite transforms fail. Upgrade older readers before opening
v2 files; they must reject the newer version. glTF import itself does not silently
instantiate entities or discard a scene: the caller chooses ownership/mapping.

## Sample and verification

Run `build/debug/RenderShowcase3D` (named `Scene3D` before P18): arrows orbit, S toggles shadows, B bloom, F FXAA,
Escape exits. `--spheres` loads Khronos' textured metal/roughness grid. Scripted
capture: `--frames 180 --capture /tmp/scene3d-frames`; the files capture the owned
640x360 target regardless of window DPI. The sample uses scene hierarchy, model
import, sky/IBL, point/spot/directional lights, shadows, post and statistics.

Run `ctest --test-dir build/debug -L render3d --output-on-failure` for CPU import,
math/hierarchy and real-context images. Headless graphics tests skip with 77;
a skip is not acceptance. CI uses Mesa llvmpipe under Xvfb; a dedicated sanitizer
job instruments cgltf, the engine and image decoder. The mutation corpus and
image tests must also pass with ASan/UBSan and leak detection. Resource counts
must return to baseline after renderer/model teardown, including timer queries.

Three Khronos-cube PBR references come from the independent standard-library CPU
ray tracer (`scripts/render3d_cpu_reference.py`). Other scene captures are frozen
regression images; they do not independently prove lighting correctness.
Reference tolerances/provenance are in `tests/render3d/references/README.md`.
Engine-authored corpus fixtures regenerate with `scripts/generate_gltf_fixtures.py`.
Khronos model licences and pinned checksums are in `tests/assets/gltf/`.

The predecessor P12–P13 branch remains unfinished. These checks exercise its
existing tests as regression coverage; passing them does not replace Gate A's
manual review, platform runs, soak, documentation or release requirements.

P17 extends Mesh with four joint indices/weights and ModelData with rig/clips.
`Model::Instances(root, &pose)` produces skinned draws and conservative animated
bounds; the same skinning runs in shadows. See [physics and animation](physics-animation3d.md).
