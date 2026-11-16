# ADR 0005: Jolt physics and glTF skeletal animation

Accepted for P16–P17 on 2026-11-16. Confirms roadmap §5.5's Jolt choice. This
owner-requested combined branch starts from P14–P15; Gate A and the predecessor
review/platform gates remain open. It does not authorize a release or merge.

Use Jolt Physics 5.6.0 at the exact commit/hash in `third_party/jolt/README.md`,
behind the engine-owned `Physics3D/World` Pimpl. Use Jolt's default allocator,
16 MiB TempAllocatorImpl and JobSystemThreadPool (two workers by default), not
P20 engine jobs. Register types/factory once across live worlds, join jobs before
Step returns, and destroy characters/constraints/bodies before the shared runtime.
RTTI is enabled consistently because the debug renderer derives from Jolt's
DebugRendererSimple. No Jolt type enters the public API. Frozen per-world layer
filters avoid concurrent configuration writes. World control stays on one thread.

Build Jolt with CROSS_PLATFORM_DETERMINISTIC and optional x86 ISA extensions off,
without changing the engine compiler flags or enabling IPO. Verification promises
bit-identical replays within one compiler/platform build, not networking lockstep
across architectures or compiler versions. Physics is fixed-step; interpolation
only reads previous/current transforms. Supported shapes are box, sphere, capsule,
cylinder, convex hull and static triangle mesh. Constraints are fixed, distance
and hinge; CCD is an opt-in LinearCast. CharacterVirtual implements grounded
capsule motion, stair stepping, slope limits, jump and moving-platform carry.
Use Y-up metres and rigid physics poses; root Scene Transform3D bindings preserve
render scale. Parent-aware physics authoring and scene serialization of bodies
are future work, outside P16's transform sync scope.

Keep basic spatial audio in miniaudio's documented sound/listener API. Spatial
voices configure inverse-distance attenuation before starting playback; existing
2D voices retain their nonspatial behavior. SetListener and SetSpatial belong to
the existing audio control thread. Do not share user callback state with the mixer.

Extend the existing bounded glTF importer to skins and TRS animation. Support
four influences/vertex, 128 joints/skin and STEP/LINEAR/CUBICSPLINE, keeping morph
weights, compression, IK, retargeting and additive layers excluded. Skin palettes
use inverse(mesh world) * joint world * inverse bind. Rig/clips are immutable,
owned by ModelData and borrowed by Animator; sampled Pose owns local/world values.
Animator crossfades poses (shortest-path quaternion blend), advances the source
clip, buffers named events and optionally extracts translational root motion.
Root deltas blend during fades, avoiding jumps between clips with different root
origins. Interrupted fades use the captured current pose and zero source motion.
1D spaces interpolate adjacent points; 2D spaces use explicit caller triangles,
barycentric weights and nearest-edge projection outside the hull.

Use a GL 3.3 texture buffer for per-instance palettes (16,384 matrices/frame,
128/instance), retaining mesh instancing and the same skinning in shadow passes.
The palette is not a uniform array, so the 100-character scene needs one main
mesh draw. Joint-transformed bind bounds conservatively enclose weighted vertices;
frustum/shadow culling uses these animated bounds. Track palette, VAO and debug
line resources in the existing leak counters. No newer GL requirement is added.
