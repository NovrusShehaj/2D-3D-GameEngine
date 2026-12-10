# ADR 0002: kinematic AABB collision; defer Box2D

Accepted 2026-11-16 for P10.

Gate A needs predictable platformer movement, not a rigid-body solver. Use
engine-owned swept axis-aligned boxes, tile-grid expansion, a spatial hash,
and a gameplay controller. Broadphase candidates and ties are sorted by stable
body ID so hash iteration cannot change simulation order.

Slopes are deferred. Every surface in this phase is horizontal or vertical.
One-way platforms test the top face while moving downward from above. A future
slope implementation needs its own shape, support, seam, and feel regressions.

Box2D is deferred until a game requires impulses, rotation, joints, or stacked
rigid bodies. It should be a separate adapter, not silently alter the kinematic
controller. No Box2D source or dependency is added here. The 1,000 moving-box
benchmark measures collision sweeps, not rigid-body stacking.

Movement rejects initial solid penetration. Level construction must place
characters outside solids. Moving platforms update first, explicitly ignoring
their rider in Move's ignoreBody argument; the controller carries by the actual
platform displacement and sweeps against the remaining world. Crushing is
outside the tuned sample: level designers must leave rider clearance. Supporting
multiple riders and crush/push gameplay requires a future platform policy.

This keeps the P13 movement tunables independent of a general-purpose solver.
