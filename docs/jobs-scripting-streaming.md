# Jobs, async assets, Lua and streamed worlds

P20–P22 APIs are additive. These APIs are now merged into `main` as part of the
experimental 3D stack; Gate B is still not passed. Decisions and exclusions:
[ADR 0008](adr/0008-jobs-and-world-streaming.md), [ADR 0009](adr/0009-lua-gameplay-extension.md).

## Jobs and ownership

```cpp
Engine::Jobs::JobSystem jobs(2, 1024);
auto completed = jobs.Submit([] { /* CPU-only work with private data */ });
completed.get(); // caller receives exceptions
jobs.WaitIdle();
jobs.Shutdown(); // drains and joins; idempotent
```

Workers are background threads: on Linux they run as `SCHED_BATCH` (same fair
CPU share, no wakeup preemption), so a worker woken by `Submit` does not
preempt the submitting thread. Before this, P25 measured navigation submissions
that took 1.5–1.7 ms of wall time for 0.3–0.5 ms of CPU, each with an
involuntary context switch. Setting it needs no privileges; if it is
refused the worker keeps the default policy.

Submit/GetStatistics are thread-safe. Full queues reject immediately. Jobs must
not wait for other jobs in their own pool; WaitIdle/Shutdown reject worker calls.
The pool owner controls lifetime and shutdown. Do not destroy it on a worker or
race concurrent Shutdown calls. Shared data in your callable still needs your
synchronization; the pool does not make arbitrary engine APIs thread-safe.

Logger level is atomic; sink replacement/invocation is serialized, including
ResetSink waiting for callbacks. Callbacks may reenter logging but must not wait
for another logging job while holding that sink. History snapshots are protected.
AssetManager, Scene, audio control, rendering, Profiler and the global Memory
service/frame arena stay on the main thread. Workers may use independent allocator
instances; the shared backing-count diagnostic is atomic. Worker decode uses local
parser/decoder data and standard heap storage. No parallel renderer/ECS or Jolt
job-system replacement is introduced.

## Async asset decoding and upload

```cpp
Engine::Assets::AssetManager assets(&device, assetRoot);
Engine::Assets::AsyncAssetLoader loading(assets, jobs);
auto request = loading.Request<Engine::Assets::TextureAsset>("tileset.png");
// Once per rendered frame on the same context/owner thread:
auto stats = loading.Pump({8, 1024 * 1024, 2.0});
if (loading.GetState(request) == Engine::Assets::AsyncState::Ready) {
    auto texture = loading.Take<Engine::Assets::TextureAsset>(request);
    // Use assets.Get(texture); eventually assets.Release(texture).
}
```

Text, Json, Texture, Audio and Model assets are supported. Models retain CPU
ModelData and own the GPU Model; include Render3D/Renderer3D.hpp when drawing it.
Synchronous Load stays available and returns cached references quickly. Model
loading is additive; check its error/placeholder contract before drawing.

Request reserves three times maxAssetBytes (default 8 MiB) against maxPendingBytes
(default 64 MiB), and enforces maxRequests. These are retained-payload reservations,
not a total process-RSS/decoder-scratch limit. Large glTF imports retain their
separate P14 allocation caps. Text/image/audio payloads and JSON/model retained
payloads are checked; model estimates include node hierarchy, skeleton and clips.
Rejected requests throw; retry after Pump/Cancel rather than spin on the render
thread. CPU decoder failures produce Failed plus GetError. A failed async request
does not publish a placeholder or change the existing cached asset.

Pump counts CPU cache publications as commits as well as GPU uploads. Its budget
limits commits, nominal upload bytes and elapsed admission time. If one asset
exceeds the byte budget it fails with a cook-smaller-chunks diagnostic. Individual
GL calls cannot be preempted: budgetOverruns and pumpMilliseconds report actual
elapsed time, including driver/OS delays. Cancellation never destroys GPU data on
a worker; ready cancellation releases the loader's cache reference. Take transfers
that reference to the caller and invalidates the ticket. Cache/jobs/context must
outlive the loader; Shutdown waits for its jobs and releases unclaimed references.

JSON rejects excessive depth (>128), nodes, paths and flattened payloads before
recursive parsing/flattening can exhaust a worker stack. Existing valid assets
and scene JSON v1/v2 remain supported; unusually deep/large documents now fail
explicitly. Async publication and synchronous reload are separate operations;
existing HotReloader still uses its documented synchronous development path.

## Lua gameplay

```cpp
Engine::Scripting::ScriptHost host;
host.scene = &scene; host.input = &actionFrame;
host.audio = &audio; host.physics = &physics; host.assets = &assets;
Engine::Scripting::LuaRuntime script(host);
std::string error;
if (!script.LoadAsset("scripts/controller.lua", error)) { /* show diagnostic */ }
if (!script.Update(1.0f / 60, error)) { /* contain/disable failed script */ }
```

The controller fixture in tests/assets/scripts shows the API. Top-level code must
be free of host mutations; create entities/play sounds from update(dt). Services
are optional but their borrowed addresses must remain stable and outlive the VM.
Default caps: 4 MiB VM allocation, 256 KiB source, 64 KiB text reads, 100,000 Lua
instructions/call, 256 owned entities and 32 owned voices. Delta must be finite
and 0–10 seconds. Each public VM call is protected, including numeric queries.
C++ host allocation/driver costs are outside the Lua instruction counter.

Bindings:

| Lua function | Behavior |
| --- | --- |
| engine.create(x,y,z) | Return an owned generational Transform3D entity table |
| engine.destroy(entity) | Destroy an entity owned by this script |
| engine.position(entity) | Return x/y/z of a live Transform3D |
| engine.set_position(entity,x,y,z) | Update a live Transform3D |
| engine.input(actionId) | Return value, held, pressed from the host snapshot |
| engine.read_asset(path) | Read capped root-confined bytes as text |
| engine.ray(x,y,z,dx,dy,dz) | Return hit body/fraction/position/normal/character, or nil |
| engine.overlap(x,y,z,radius) | Return bounded sphere-overlap body handles |
| engine.play(path,loop) | Play bounded SFX, returning an owned voice ID |
| engine.stop(voice) | Stop an owned voice |
| engine.volume(bus,value) | Set master/music/SFX volume (bus 0/1/2) |

No OS/IO/package/debug/coroutine API, dynamic load, metatable mutation, script
protected-call escape or string-pattern backtracking is available. Read errors,
loops, allocation limits and stale handles return diagnostics rather than leave
the host through an exception. Earlier mutations in a failed Update persist.
GetNumber queries globals through a protected call. ReloadIfChanged keeps the
old VM on failure; success resets Lua state and releases old owned entities/voices.
It does not migrate state or promise that arbitrary untrusted native VM code is
safe. C++ remains the primary engine implementation language.

## Cooking and archives

```sh
cmake --build build/release --target AssetCooker StreamingFlythrough --parallel 2
build/release/AssetCooker --terrain-grid build/world.pack 512 512
build/release/StreamingFlythrough --archive build/world.pack
```

The reference cook writes 262,144 distinct cells, 17x17 height samples spaced two
metres apart, plus static house placements. Cells are 32 metres wide. The packed
file is about 316.4 MiB; it is not loaded in full. Each validated cell is decoded
into terrain LODs and a static prop proxy on workers. The own-authored reference
world is procedural content, not external model/terrain data.

For explicit files and a full archive verification (no graphics context needed):

```sh
build/release/AssetCooker --files /path/to/product build/product.pack \
    level.map maps/level.json texture.tiles textures/tiles.png
build/release/AssetCooker --verify build/product.pack
```

Each pair is an archive entry name and a canonical product-root-relative source.
The input order may be dependency order; the GEPACK1 index and payload layout
remain lexically sorted, so identical file bytes and entry names cook identically
even from separate product roots and different input order. The command accepts
portable UTF-8 entry names via the C++ archive API; use ASCII CLI arguments for
portable Windows command-line behavior. For shipping, use the versioned manifest instead of listing files:

```sh
build/release/AssetCooker --manifest /absolute/product/root \
    /absolute/product/root/manifest.json build/product.pack
```

The cooker shares the engine's manifest parser, dependency ordering and verified
byte reader. It validates dependency-first and publishes archive entries named
by stable asset ID in canonical lexical order. Each source's declared SHA-256
must match the bytes in both cooking passes. All declared assets, including
runtime-optional assets, must be present and valid for this offline shipping
cook. Input source caps are 1 MiB for text/Lua/GLSL, 4 MiB for JSON/glTF,
16 MiB for common images, 32 MiB for WAV/OGG/MP3, and 64 MiB otherwise;
extension comparison is ASCII case-insensitive. JSON and glTF documents use the
engine's bounded JSON parser. Media formats are otherwise packed without
decoding; asset-specific runtime decoding and retained-memory limits remain
separate checks. `--files` remains an explicit file cook, not a manifest validator.

PackedArchive::Cook validates explicit files before writing and rechecks bounded
file size and byte checksum in the second pass. CookGenerated accepts a
deterministic two-pass generator without holding all payloads in memory. Both
reserve a unique sibling staging directory, verify the staged index and every
payload checksum, then rename over the destination without deleting it first.
A normal failure before publication preserves the prior archive; a process
terminated mid-cook may leave its uniquely named staging directory. This
provides atomic publication, not power-loss durability. A locked Windows output
may fail; close readers before replacing an archive. Root-relative inputs cannot
traverse .., absolute paths or outside-root symlinks; content roots and output
parent directories must be controlled by the caller (not concurrently mutated
by an untrusted writer). Readers check magic/version, index/name/count/range
limits, exact contiguous layout and per-entry checksums; each Read has a byte
cap and independent stream. VerifyAll checks all payloads using one bounded
entry buffer. Archives must remain immutable while readers exist. FNV checks
detect accidental corruption, not authenticity. No automatic decompression or
network file service is implied.

## Streaming, LOD and origin rebasing

Construct WorldStreamer with a shared immutable archive, a job pool, a backend
and StreamingConfig. The backend uploads a decoded CellPayload on the main thread,
returns its owned CellResource plus byte count, and shifts live resources when
the origin changes. The reference StreamingFlythrough backend owns GPU models and a static
Jolt HeightField per cell. Shutdown streaming before its backend/context/jobs.

Update takes up to eight StreamingVolumes with double global positions and
load/unload radii. Volumes are XZ footprints over horizontal terrain cells.
The unload radius must exceed the load radius; retained cells between them stop
boundary thrashing. Desired cells are enumerated locally, distance-prioritized,
reserved before dispatch, and limited by maxConcurrent/maxResidentCells.
Malformed or over-budget cooked content and archive entry validation failures
(missing entry, entry over the 64 KiB read budget, checksum mismatch) are
quarantined permanently (`quarantinedCells`, with the deprecated `failedCells`
alias kept in sync) because an immutable archive cannot repair them; recreate
the archive/streamer after fixing the asset. Backend upload and archive I/O
failures are transient: the cell is retried after a per-cell exponential
backoff (100 ms, doubling, capped at 30 s) and is never blacklisted.
`GetLastError` and the `failures` counter expose both kinds.

Defaults: 128 MiB resident+reserved nominal asset payloads, 1 MiB per-cell decoded
CPU/GPU limit, two concurrent jobs, 128 resident cells, one commit/512 KiB upload
per frame, and 2 ms measured main-thread admission. Reservations also cover a
commit's transient payload. Since P25, an Update whose budget is already spent
still starts one request and publishes one ready cell (and rebases once the focus
is beyond twice the origin threshold), counting a budget overrun: under slow
builds or heavy load streaming slows down instead of starving (previously
0 loads in 60 s under ASan). Applications that need residency to depend only on
position (deterministic tests) can raise mainThreadMilliseconds. Backend byte counts must include GPU and physics
payloads it owns. The ceiling excludes catalog metadata, allocator/driver overhead,
OS file caches and unrelated game state. Resident views borrow pointers valid only
until the next Update/Shutdown; retaining extra payload/resource owners bypasses
this ownership model and is unsupported.

Terrain offers validated height sampling, meshes at steps 1/2/4 with skirts,
measured geometric errors and projected-error selection with hysteresis. Physics
uses the full-resolution heightfield. HLOD switches each cell's static prop group
between detailed children and one simplified aggregate, with distance hysteresis.
The reference proxy approximates roofs with bounding blocks; it is deliberate
far-distance geometry reduction, not arbitrary mesh simplification.

Global Position uses doubles. Convert to Vec3 only relative to GetOrigin. At the
configured distance threshold the origin snaps to a grid, and the backend shifts
physics and all application-owned render/scene coordinates before new publication.
Physics3D::World::Rebase preserves velocity, constraints and interpolation history,
and refreshes character contacts. Repeated body changes also maintain Jolt
broadphase nodes while paused. The reference test preserves sub-metre offsets
near 1e9 global coordinates. Arbitrary scene/audio/camera values outside the backend
are the caller's responsibility; unregistered global positions are not found by
reflection. Default cell bounds are configurable; choose them for your archive.

## Verification and budgets

```sh
ctest --test-dir build/debug -L 'jobs|scripting|streaming' --output-on-failure
build/release/StreamingFlythrough --archive build/world.pack --frames 1200 --verify-budgets
build/release/StreamingTests --soak-seconds 7200 --archive build/world.pack
```

The first command includes a real-context fly-through and image/resource checks;
without a display graphics tests skip with 77, which is not acceptance. CPU tests
cover cancellation, randomized lifetimes, malformed archives/cells, known terrain
sampling/LOD, HLOD hysteresis, full-resolution collision and rebasing. Lua tests
exercise every binding, malicious scripts and reload failure. The explicit timing
flag is for the owner-named local reference workload in Release; other compilers,
sanitizers, drivers or concurrent load are diagnostic runs, not the same budget
measurement. Soak logs report real elapsed time, balanced live/retired resources,
peak payloads and observed timing overruns; timing is never silently clamped.

CI runs the entire suite under TSan, including optional DevUI and real GL, with
engine/Jolt/audio workers enabled. LP_NUM_THREADS=0 isolates Mesa's uninstrumented
raster-worker synchronization; no TSan reports are suppressed. A positive control
proves that the same runtime detects an intentional race. The original Jolt issue
and its functional failing/passing backport regression are retained as evidence.
A workflow_dispatch option runs the real two-hour streaming soak. Hosted execution
and supported-OS acceptance remain separately tracked in the roadmap.

`StreamingImages --verify-budgets` additionally records each async asset pump
(texture/model/audio plus duplicate concurrent image requests) and asserts the
same 2 ms reference budget. Its ordinary CTest invocation reports timings without
applying a different machine's performance threshold.

Lua audio limits check both the current source file and the actual cached
encoded payload. Host-side file replacement therefore cannot make an older,
larger cached asset bypass the script cap; rejection releases the temporary
cache reference and starts no voice.

P25 renamed the P22 fly-through binary from `OpenWorld` to `StreamingFlythrough`
(same source and flags); `OpenWorld` is now the sandbox prototype
([guide](sandbox.md)). The P22 evidence logs keep the old name.
