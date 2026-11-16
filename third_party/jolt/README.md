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
