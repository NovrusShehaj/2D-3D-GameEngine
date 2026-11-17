# ADR 0008: Owned jobs, async publication and bounded world streaming

Accepted for P20/P22, 2026-11-17. The owner explicitly approved P22 and a combined
P20–P22 branch. That satisfies P20's evidence-of-need alternative. Gate B remains
open; this work does not pass it or authorize a release. The owner approved a
128 MiB streamed CPU/GPU asset-payload ceiling and 2 ms main-thread streaming
budget on the current workstation. These are P20/P22 reference-workload limits;
they do not replace Gate B's separate frame-time/reference-hardware decisions.

Use a bounded FIFO pool of std::threads, condition variables and packaged-task
futures. Submit never blocks waiting for queue capacity: full/stopped queues
reject; job exceptions propagate through futures. Owner shutdown drains and
joins; jobs cannot wait for their own pool. No rendering, global frame-arena use
or parallel scene scheduling runs on workers. Worker code uses private heap data
or separately owned allocators. Jolt keeps its independent worker pool.

Keep AssetManager and GPU objects on the owner/render thread. AsyncAssetLoader
uses independent CPU decoder state and future publication; worker tasks never
capture a cache/GPU pointer. Cancellation retires pending CPU results, and
shutdown waits for this loader's outstanding work. Request reservations, request
count, CPU payload size and per-pump byte/count/time budgets bound admission.
A GL upload is indivisible: its measured overrun is reported, never hidden.
Cook small chunks and measure Release on the reference host; time admission
cannot preempt a driver call or guarantee hard real-time scheduling under OS
preemption. The reproducible fly-through has an explicit strict timing flag.

The thread-safety audit changes logger level to atomic and serializes sink
replacement/invocation with a recursive mutex; shared callback ownership preserves
mutable state and safe reentrant replacement. History detachment waits for sink
completion. The global Memory service/frame arena and Profiler stay confined to
the main thread. Independent allocator instances may be owned by workers; their
shared backing counter is atomic. The cache remains confined, retains generations
across shutdown/reuse and avoids duplicate cached decoding/uploads. stb image
orientation is thread-local. JSON has nesting/node/decoded-payload bounds; glTF
keeps its own allocation/path limits. Async model accounting includes rigs/clips.

PackedArchive is a deterministic, versioned little-endian index and contiguous
payload file, with bounded names/ranges and per-entry FNV-1a corruption checks.
It is not an authenticated/network archive. Cooker reads are asset-root confined;
generated cooks are two-pass and reject nondeterministic output. Publish only
a validated temporary archive. Readers hold an immutable index, open independent
range streams and verify payload checksums; do not replace an open archive.
Small asset entries avoid reading/mapping the whole world. No compression is
required for this baseline; offline tools can be extended deliberately.

Partition terrain into fixed horizontal XZ cells, each containing a heightfield
and a static prop group. Streaming volumes are circular XZ footprints with
separate load/unload radii. Query only bounded cell ranges around up to eight
volumes; do not scan the entire catalog each frame. Distance-prioritize requests,
reserve before dispatch, cancel out-of-range work, and quarantine failed cells.
CPU workers build three terrain meshes and a prop-group HLOD proxy. The owner
creates/destroys GL/Jolt resources within a per-frame budget. Borrowed resident
views expire at the next update. Backends must return their resource byte count
and release resources on the control thread; reference backends also count physics
payload. The memory ceiling covers nominal owned/reserved asset payloads, not
catalog metadata, STL/driver overhead, OS caches or the rest of the game process.

Terrain uses full-resolution static Jolt HeightField collision independent of
render LOD. Render meshes use error-based screen projection and hysteresis;
perimeter skirts conceal inter-LOD cracks. Static props select their individual
meshes or one cell aggregate, never both. This is one HLOD hierarchy level;
arbitrary octrees/automatic mesh simplification are outside this implementation.
Double global positions are converted only relative to a quantized double origin;
rebasing shifts registered render data, rigid-body snapshots and character/contact
state on the fixed/control thread. Scene/other game systems must participate in
the backend's rebase callback; the streamer cannot find arbitrary application
coordinates automatically.

Whole-suite TSan exposed Jolt 5.6's already-finished-job barrier publication issue.
Backport the exact upstream 5.7 completion-ordering/capture-lifetime fix through
a reviewed include overlay, keeping the pinned solver and source tree unchanged.
The original header hash, overlay hash, minimal diff and upstream Git blob are
recorded in third_party/jolt. A late-registration/capture-destruction regression
fails against the original library and passes with the patch. Do not suppress it
or disable Jolt workers. TSan real-GL validation uses LP_NUM_THREADS=0 to isolate
an uninstrumented Mesa raster queue; engine/Jolt/audio workers remain enabled,
all tests still run, and no race reports are suppressed. Preserve the original
external-driver report and do not certify Mesa's multithreaded implementation.

The first long paused-world soak exposed a second Jolt integration constraint:
individual Add/Teleport/Rebase operations retire broadphase tree nodes that a
normal PhysicsSystem::Update would reclaim. Keep a bounded mutation counter and
periodically OptimizeBroadPhase before the fixed pool exhausts, even while paused.
Reset that counter after normal simulation steps. A fresh-symbol 30,000-body
paused-window churn regression reproduces the original out-of-nodes assertion
and passes with maintenance. The real-hour soak also runs fixed physics updates;
the dedicated paused regression ensures that update is not masking the fix.
