# Jolt Physics dependency

Jolt Physics 5.6.0, MIT, upstream https://github.com/jrouwe/JoltPhysics
Commit: `e77f175595e64cb44218cc9d9d56fc365ad0e36a`.
Archive SHA256: `1f32328fb763135de10a244568d6ccb2ed9b1e6593fafe6dc6db5b2719d330bd`.

`cmake/JoltDependency.cmake` fetches the unmodified full-commit archive and verifies
its hash. Source archives contain this pin and notice, not Jolt's source tree;
first configuration needs network access or an existing FetchContent cache.
For offline builds extract the verified archive and configure with
`-DFETCHCONTENT_SOURCE_DIR_JOLT=/absolute/path/to/JoltPhysics-source`.
That override is trusted local input: the caller must verify its provenance.
Installed packages include the static Jolt library and this notice; engine public
headers do not expose Jolt types. No Jolt headers are needed by engine consumers.

ADR 0005 records allocator, job, determinism and CPU-feature choices. The adapter,
Jolt source and tests are instrumented together in sanitizer builds. Integration
review: MIT permits static redistribution with its notice; the engine adapter
accepts validated engine-owned shape data, rather than exposing Jolt's object
stream/file deserializers. Malformed glTF is handled by the bounded cgltf path.
This records the integration review, not a claim of a complete upstream security
audit. Jolt source changes/upgrades require a pin/hash/notice update and real
physics/sanitizer regressions.

## P20 job-completion backport

The physics archive remains pinned to 5.6.0. `compat/Jolt/Core/JobSystem.h`
backports the job publication/lifetime fix from upstream v5.7.0 (Git blob
`a89c5f716e8f29adba0f8d165fc90a8d280bebf1`): release/acquire when registering a
barrier after a job completes, completion-state release/acquire, and destruction
of captured job state before completion is published. The 5.6 solver is unchanged.
A whole-suite TSan run exposed reuse of PhysicsUpdateContext::Step storage without
a happens-before edge from an already-finished contact callback. This patch fixes
the synchronization, rather than suppressing the report or disabling Jolt jobs.

Provenance: https://github.com/jrouwe/JoltPhysics/blob/v5.7.0/Jolt/Core/JobSystem.h
The minimal diff is `job-barrier-backport.patch`; the overlay checksum is in
`compat/SHA256SUMS`. CMake checks the original header's SHA256 and puts the
reviewed overlay first for Jolt and its private engine adapter. The caller's
source tree is never modified. Source packages include the overlay; installed
packages contain the already-compiled static library and these notices. Public
consumers still require no Jolt headers. This is a documented local modification,
not a claim that the compiled dependency is entirely upstream-unmodified.
