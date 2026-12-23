# 3D physics, skeletal animation and spatial audio

P16–P17 add engine-owned APIs in `Physics3D/World.hpp` and
`Animation/SkeletalAnimation.hpp`. See ADR 0005 for integration decisions and
`third_party/jolt/README.md` for the pinned dependency and offline builds.

## Fixed-step physics

```cpp
Engine::Physics3D::World physics; // 60 Hz, Y-up metres, two Jolt workers
Engine::Physics3D::BodyDesc floor;
floor.shape.halfExtents = {10, .5f, 10};
floor.pose.position = {0, -.5f, 0};
physics.AddBody(floor);
Engine::Physics3D::BodyDesc box;
box.motion = Engine::Physics3D::Motion::Dynamic;
box.pose.position = {0, 3, 0};
box.continuous = true;
auto body = physics.AddBody(box);
// Application::FixedUpdate; WorldConfig::fixedDelta must match its fixed rate:
physics.Step();
// Rendering only; alpha comes from Application::GetInterpolationAlpha():
auto pose = physics.Interpolate(body, .5f);
```

World and all its control/query methods belong to one thread. Step joins Jolt
jobs before returning. Several worlds may coexist on that control thread; the
last world releases registered Jolt types/factory. World is neither copyable nor
movable. Shutdown is idempotent; use-after-shutdown and stale getters throw.
IDs are world-local, never reused, and must not be transferred between worlds.
RemoveBody removes attached constraints. Get counts after Shutdown must be zero.

Shapes: boxes use positive halfExtents; spheres radius; capsules/cylinders radius
and halfHeight (capsule halfHeight excludes hemispheres). Hulls use >=4 points;
triangle meshes use indexed triangles and are static only. Dynamic mass is in kg;
friction/restitution and initial velocity are validated. Jolt's default contact
penetration slop is 0.02 m; it permits a resting half-metre box near y=0.48. This
is solver tolerance, not cumulative sinking. Max linear body velocity is 1000 m/s;
CCD is off unless `continuous=true`. The recorded regression fires a 0.2 m box
at 500 m/s against a 0.02 m wall. It does not promise arbitrary geometry/speed
combinations or cross-platform lockstep determinism.

Configure the symmetric 32-layer collision matrix before adding the first body
or character. Each body has one layer; ray/shape/overlap queries accept a bitmask
and optional ignored handle. Ray/shape casts take a displacement, returning a
fraction along that displacement. Shape query geometry must be convex. Hits have
an engine handle plus `character` tag; overlap handles can identify either body
or character. GetPose/GetVelocity/Interpolate accept both kinds. Body mutations
require rigid-body handles. Contact/trigger event APIs are outside this phase.

Constraints use world-space anchors: fixed, distance (min/max length), or hinge
(axis and angular limits). At least one body must be dynamic. MoveKinematic
sets the target reached on the next fixed step; Teleport resets interpolation.
SetVelocity/AddImpulse act on dynamic bodies.

CharacterVirtual capsules use centre-based poses. Defaults: radius .3, cylinder
halfHeight .6, max slope 45 degrees, step height .35, ground stick .3 and jump
speed 5 m/s. SetCharacterInput supplies desired X/Z velocity and a one-tick jump
request; call before Step. Character motion handles stairs, slopes, ground gravity
and moving-platform velocity; it is kinematic, with no separate engine solver.
GetCharacterPose interpolates; IsCharacterGrounded reflects the last step.

`SyncTransforms(scene, bindings, alpha)` copies interpolated poses into existing
root Transform3D entities, preserving scale. It rejects stale/parented bindings;
physics does not implicitly create/serialize entities or colliders. DebugDraw
returns triangle-edge `DebugLine3D` geometry; pass it as Renderer3D::Render's final
argument. It is optional and can be expensive for detailed meshes.

## Animation and rendering

```cpp
// ModelData loaded through GltfLoader, GPU Model created on the render thread:
Engine::Animation::Animator animator(data.rig, data.clips);
animator.Play(0);
animator.Update(1.0f / 60);
auto instances = model.Instances(Engine::Mat4{}, &animator.GetPose());
renderer.Render(camera, instances);
```

ModelData now owns Rig and Clips. Animator borrows them: keep their lifetime and
addresses stable and do not mutate them during playback. RestPose, SampleClip,
BlendPoses and SkinMatrices are usable without a graphics context. Rig parents
index the full glTF node array. Skins have <=128 joints and inverse bind matrices;
missing inverse binds mean identity. Vertex joint indices index the skin palette,
not the node array. Four nonnegative weights are normalized on import. Additional
influence sets, morph targets, compression and non-TRS animation are rejected with
a diagnostic; output remains unchanged on failure. Matrix nodes may be static
ancestors but cannot be TRS animation targets. Zero scales are unsupported.

Limits retain the P14 parser/path/allocation budgets, plus <=256 clips, <=10,000
channels/clip and <=8 million animation output floats per import. STEP, LINEAR
(shortest quaternion slerp) and glTF cubic Hermite with time-scaled tangents are
supported. Times must be finite, nonnegative and strictly increasing. Looping
wraps at duration; nonlooping holds endpoints. Time zero is the first key.

Play(clip, loop, fadeSeconds) crossfades from the running clip; an interrupted
fade captures its current pose. Update accepts finite 0–10 seconds. Drain
TakeEvents regularly: at most 4096 pending occurrences are allowed. Events are
engine-authored ClipEvent entries (glTF has no standard named event channel).
Only destination-clip events fire during a fade, in chronological/input order,
for the interval (previousTime, currentTime]; an event at zero fires on subsequent
loop boundaries. No user callback runs from animation or the audio mixer.

BlendSpace1D interpolates sorted adjacent sample points with clamped endpoints.
BlendSpace2D accepts points plus explicit nondegenerate triangles; inside it uses
barycentric blending, outside nearest-edge projection. Both sample a shared
normalized clip time. They return a Pose for Model::Instances or BlendPoses.
SkeletalStateMachine owns named states/transitions and an Animator. It reads float
parameters (missing = 0), checks transitions in insertion order, takes at most
one per Update, honors a minimum normalized exit time, and then advances the
selected state's speed-scaled clip. Greater/Less/Equal comparisons are available.
The existing 2D AnimationStateMachine remains a separate API.

SetRootMotion(node, true) extracts per-update local translation, including full
loop displacement, and removes it from the sampled pose. Apply GetRootMotionDelta
to movement (the sample turns it into character velocity). Rotation extraction
is not implemented. During a crossfade, source/destination deltas blend; an
interrupted fade's captured source has zero velocity. Use fixed updates for
predictable movement. RootMotion is optional and off by default.

GPU palettes use GL 3.3 texture buffers, <=128 matrices/instance and <=16,384 per
frame. Each instance retains its palette through shared ownership. Conservative
animated bounds participate in frustum and shadow culling. Main and shadow passes
use the same skin transform. Destroy GPU Model/Renderer before their GL context.
FrameStatistics adds skinnedInstances and debugDrawCalls. 100 instances with
separate phases share one main mesh draw when materials/mesh/winding match;
shadow passes have their own draws. This is a recorded count, not a Q9 budget.

## Spatial audio

PlaySpatial(asset, settings, bus, loop), SetSpatial(voice, settings) and
SetListener(position, direction, up) configure miniaudio 3D position/panning and
inverse-distance attenuation. Settings validate positive minDistance,
maxDistance >= minDistance and nonnegative rolloff. Beyond maxDistance attenuation
is clamped, not culled. Listener direction/up must be nonzero and nonparallel.
Units should match world metres. Existing Play is nonspatial. Audio control stays
on its existing thread; device mixing uses miniaudio's documented API. Focus,
buses, null device and shutdown behave as before. Tests mix known near/far and
left/right signals; per-OS physical listening remains an explicit manual check.

## Sample and validation

Run `build/debug/PhysicsAnimation3D`: WASD move, Space jump, F collider overlay,
Escape close. `--frames 180 --capture /tmp/p16-frames --null-audio` produces a
scripted physics walk and PPM frames; `--crowd` renders 100 animated humanoids;
`--root-motion` demonstrates extracted locomotion. Focus loss pauses audio.
The own-authored fixture regenerates with `scripts/generate_animation3d_fixture.py`.

Run `ctest --test-dir build/debug -L 'physics3d|animation3d|audio' --output-on-failure`.
Images need a display (Mesa/Xvfb works); skipped images do not count as acceptance.
Physics tests compare bit-identical poses at 30/60/144/irregular uncapped render
schedules, using the same 60 Hz simulation. They cover stacks, CCD, stairs,
walkable/steep slopes, platform carry, layers, queries, constraints and teardown.
Pose tests check known linear/step/cubic/quaternion keys, blends, transitions,
loop events/root motion and malformed imports. Four sampled GPU images compare
with CPU-deformed geometry; known-key pose tests independently check matrices.
100-character count and GPU resource return-to-zero are asserted. Run
`build/release/Physics3DTests --benchmark` for the 1000-body/300-step CSV baseline.
Sanitizer builds instrument Jolt and the full import/skinning path. The existing
audio TSan job now exercises concurrent spatial updates and mixing.
