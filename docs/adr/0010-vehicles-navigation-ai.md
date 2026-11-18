# ADR 0010: Vehicles, navigation and the behaviour framework

Accepted for P23, 2026-11-17. The owner requested P23–P25 on one combined branch
(`feat/production-readiness-p23-p25-sandbox-gate-c`), overriding the proposed
`p23a`/`p23b`/`p23c` branch family. Gates A and B remain open; this is an
implementation decision, not a release decision.

## Vehicles: Jolt's wheeled-vehicle constraint behind the engine API

`Physics3D::World::AddVehicle` wraps Jolt 5.6's `VehicleConstraint` with a
`WheeledVehicleController`, already compiled into the pinned Jolt. No second
physics library and no Jolt type in public headers. A vehicle is described by
axles (attachment, suspension travel/frequency/damping, wheel radius/width,
steering, brake/handbrake torque, engine-torque share, anti-roll bar); its ID
is the chassis body ID, so poses, interpolation, ray-ignore and `RemoveBody`
work unchanged. The chassis is a box with a lowered centre of mass and swept
(`LinearCast`) motion so 40 m/s impacts cannot tunnel. Wheel transforms are
recorded per fixed step and interpolated like bodies. Input is clamped
(`throttle/steer` in -1..1, brakes 0..1) and rejected if non-finite.
Longitudinal tyre grip uses the 10x scale Jolt's own vehicle sample recommends
for its stock friction curves.

Alternatives: a custom raycast-suspension vehicle (duplicates Jolt and loses
its tested tyre/differential/transmission models) and Jolt's motorcycle/tracked
controllers (not needed for the sandbox). Determinism follows the existing
fixed-step contract; the regression scenes include a bit-identical replay.

## Navigation: Recast/Detour tiles aligned with streaming cells

Recast builds navigation tiles and Detour answers queries; DetourCrowd moves
agents. The roadmap named these libraries in §5.5; v1.6.0 (zlib) is pinned by
commit and SHA-256 like Jolt and compiled privately (`third_party/recastnavigation`).
Writing a navigation-mesh generator would take far longer than integrating the
reference implementation and would be less tested.

Tiles use the streaming cell size (32 m, cell size 0.25 m) and a fixed
navigation frame. `BuildTile` is a pure function with no shared state, so tiles
are built on `Jobs` workers; `NavTileStreamer` publishes them on the owner
thread under a per-pump budget, cancels pending builds of cells that leave and
removes tiles with their cells. Cancelled builds keep counting against the
in-flight bound until their jobs finish (a cancelled job cannot be pulled out of
the shared queue), drop their geometry at once and skip Recast work if they have
not started; a request refused at the bound is the caller's to retry. An
earlier version erased cancelled entries from its accounting, which let
request/remove churn queue unbounded work (2026-11-18 audit AUD-01). The navigation mesh copies tile data on add
(Detour patches tiles in place), so an immutable `NavTile` can be shared.
Tiles are never read from files: Detour's trusting tile parser is not exposed
to untrusted input. Areas (road, sidewalk, plaza, grass) carry per-filter costs;
areas 1–15 can be excluded. A target in an unloaded tile yields a `Partial`
path to the nearest resident polygon, and agents whose tile disappears freeze.

## Behaviour: behaviour trees, keeping the existing state machines

Decision: behaviour trees for agent decision making, with the existing
`SkeletalStateMachine`/`GameStateStack` state machines for animation and UI.

- **Behaviour trees** compose priorities ("flee if threatened, otherwise
  stroll") with explicit pre-emption: `ReactiveSelector`/`ReactiveSequence`
  re-evaluate guards each tick and halt lower-priority running branches,
  calling action halt hooks. Memory `Sequence`/`Selector`, `Parallel`
  thresholds and `Inverter`/`Succeeder`/`Repeat`/`Retry`/`Cooldown`/`Timeout`/
  `Wait` decorators cover the sandbox's pedestrians. One immutable tree is
  shared; each agent owns a small `BehaviorInstance` and `Blackboard`, so a
  thousand agents cost memory per agent only, and ticking is deterministic.
- **Hierarchical state machines** were rejected for agents: transitions between
  every pair of behaviours grow quadratically, and interrupt/resume needs the
  same halting machinery that trees provide structurally.
- **Utility AI** (scored actions) is compatible as leaf logic later; it does not
  replace sequencing.

## Crowd and traffic with level of detail

Pedestrians: `Navigation::Crowd` keeps the nearest agents (default 128) in
DetourCrowd for corridor following, local avoidance and separation; farther
agents follow straight paths without avoidance at a quarter of the update rate;
agents beyond the far radius or on unloaded tiles freeze. Transitions repath.

Traffic: `AI::TrafficSystem` moves cars along a directed lane graph with the
Intelligent Driver Model. A junction admits one car at a time and only when its
exit lane has room; because exit lanes are fed only by that junction, an
admitted car can always leave, so cars never overlap or block a junction.
Obstacles (the player, pedestrians on the road, a parked car) stop cars; an
obstacle may exempt cars already inside a junction so a car crossing in front of
the player completes the crossing instead of waiting for a player it is blocking
(a mutual wait the OpenWorld soak exposed). LOD changes only the
update rate (far cars integrate every fourth update); games map near cars to
kinematic physics proxies and mid cars to render-only instances.

Recast/Detour carries one marked local fix: DetourCrowd's proximity-grid hash
overflowed signed `int` (UBSan); a hash-checked compat copy computes it in
unsigned arithmetic (same bits on two's-complement targets).

## Foot placement

Analytic two-bone IK (bend to the reachable length, aim, twist towards the pole)
preserves bone lengths and reaches reachable targets within 1e-6 m; foot
placement lowers the pelvis to the lowest grounded foot, solves each leg, tilts
feet to the ground normal (capped) and smooths offsets exponentially. The P17
six-joint humanoid has no knees, so P23 adds an engine-authored 13-joint walker.

## Consequences

The engine gains zlib-licensed Recast/Detour code in its static library (notice
shipped). N-agent costs are measured and recorded, not budgeted: no agent count
or target frame time has been agreed (Gate C C5).
