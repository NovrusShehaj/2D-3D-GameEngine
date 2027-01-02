# Fixed-tick interaction admission (ENG-P4-005 foundation)

InteractionAdmission admits commands for trusted, stable actor and target IDs.
The caller must resolve the target and compute current availability, distance,
line of sight, ownership, and timer readiness at the fixed simulation step.
Do not populate InteractionObservation directly from a controller, packet or
untrusted script. The gate rejects stale/future ticks, duplicate/out-of-order
accepted sequences, unknown targets, distance, occlusion, and unavailable or
invalid ownership/timer transitions without updating its ledger.

Apply an accepted command once and synchronously before the next admission.
The session owns the actor sequence and must retire producers before Reset.
The caller owns authoritative gameplay state and checkpoint schema; copies of
the admission ledger support same-session deterministic replay but do not
serialize external game state. The ledger is intended for bounded, registered
simulation actors; an unbounded external request stream is not supported.

Scene3D uses stable IDs for pressure plate, lantern, exit and toast timer
events. The pressure plate and lantern/exit proximity sensors remain automatic
and do not require a line-of-sight ray (ray-based Use/Grab callers must derive
actual occlusion). Existing save state is the authority for completed triggers;
on resumed play a new session restores those flags without replaying effects.
The generic grab/release and use admission contract is covered by synthetic
tests; implementing a full player interaction controller, physical occlusion
queries, and the complete P4-002/S2 checkpoint playthrough is separate acceptance
work.
