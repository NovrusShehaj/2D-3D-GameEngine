# ADR 0004: GL 3.3 forward PBR and bounded glTF import

Accepted for P14–P15 on 2026-11-16, subject to the still-open Gate A prerequisite.
The owner explicitly requested implementing these phases on one separate branch.
The branch starts from the existing P12–P13 snapshot; it does not declare that
snapshot complete or pass Gate A.

Keep OpenGL 3.3 and the existing 2D API. Add an engine-owned Render3D boundary:
CPU ModelData and glTF import are separate from context-bound Mesh/Model GPU
ownership and Renderer3D. cgltf is pinned and compiled privately as C. No cgltf,
GLFW or OpenGL type is exposed in a public engine header.

The importer uses AssetManager's canonical-root resolver, including symlink
checks, for every external buffer/image; it also supports embedded GLB and base64
sources. A custom cgltf allocator caps parser/buffer memory at 256 MiB. Source
reads are <=64 MiB each; decoded model images total <=128 MiB, vertices <=2 million,
expanded indices <=6 million, nodes <=10,000 and hierarchy depth <=256. Accessor
ranges/alignment are checked before validation/unpacking. Output is transactional.
Unsupported required extensions, non-triangle primitives, morphing and skinning
fail clearly; they are not approximated or silently discarded. Optional animation
channels are not evaluated (P17). UV0/UV1, vertex colours, sparse vertex/index
accessors, strips/fans, default materials, node matrices/TRS, alpha modes and
negative-scale winding are supported. KHR_texture_transform, unlit and emissive
strength are supported; other required material/compression extensions reject.

The material convention is glTF metallic/roughness: sRGB base/emissive textures,
linear data textures, G roughness/B metalness, normal mapping, AO and linear
vertex colours/factors. Mips are generated, samplers retained, anisotropy clamped
to device support and applied only to linear/trilinear sampling. The shared 2D
image decoder flips rows; glTF import restores source row order for top-left UVs.

Forward GGX/Smith/Schlick lighting supports one directional, eight point and four
spot lights. GL 3.3's minimum texture-unit budget is respected. HDR RGBA16F colour
and depth textures precede ACES-fit tone mapping and one piecewise sRGB transfer.
Opaque items batch by mesh/model/winding. Transparent items sort back-to-front,
blend with depth reads and no writes; alpha-masked items also mask shadows.

Use three directional cascades with blended log/linear splits, world-origin
texel snapping and ten-unit caster extrusion; each spotlight can have its own
depth-array layer. PCF uses 3x3 taps and receiver-plane slope correction. These
are bounded conventional shadows, not an infinite-distance or contact-shadow
solution. Settings expose bias, resolution and split lambda.

Image-based ambient uses a six-face linear HDR radiance input, cosine-convolved
irradiance, GGX-prefiltered roughness mips, and a split-sum BRDF LUT. This first
version uses 16px diffuse faces, 32px/6-level specular faces, a 64px LUT and 128
integration samples. It is a basic baseline; no expensive production bake/cooker
or image-file-format API is introduced for environments.

Post processing is bright-pass/separable Gaussian bloom, lift/gamma/gain and
saturation grading, ACES-fit exposure/tone mapping, then FXAA. Independent toggles
are tested against changed output. Frustum culling transforms AABBs conservatively.
Timestamp pairs use a four-slot nonblocking ring; returned GPU samples identify
the frame measured, because availability trails CPU submission.

Every owned program, buffer, VAO, framebuffer, texture and timer query participates
in the existing live-resource counters. GPU methods require the owning context
on one render thread. A state guard restores the GL bindings/enables/viewport
changed by a 3D pass, preserving the existing renderer's cached state. Readback
and resize are explicit; timer polling never forces completion. No deferred
lighting, occlusion, GI, SSR, shadows beyond P15, or skeletal animation is added.

P17 amendment: ADR 0005 supersedes the above skinning/animation exclusions.
Skin/TRS import and GPU skinning are now supported within its documented bounds;
morph targets remain rejected. P14–P15 verification remains the historical record.
