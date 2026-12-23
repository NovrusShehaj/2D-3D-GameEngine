# P20–P22 author review, 2026-11-17

Implementation commits: `9428a75` (unmodified Lua), `98932fb` (Jolt backport),
`4ed8d67` (features), `6db77ee` (cached-audio cap). The owner approved the
combined branch, Lua and workload budgets. This review does not pass Gate B or
substitute for the repository's required cooling period after the final push.

- **Ownership/threading:** worker captures contain private CPU payloads and
  immutable paths/indexes; cache, scene, Lua, publication and GL stay confined.
  Future completion publishes data; cancelled results retire before release;
  shutdown drains this owner's jobs. Logger callback lifetime survives reentrant
  replacement; sink invocations serialize. Independent allocator diagnostics are
  atomic; the global frame arena/profiler stay confined.
- **Bounds/failure handling:** request reservations and queue capacity reject
  excess work, rather than waiting on the render thread. JSON depth/node limits,
  decoded payload accounting, archive ranges/names/checksums and terrain limits
  precede unbounded construction. Invalid uploads/cells expose errors/quarantine.
  GPU creation and failing initialization clean up before context teardown.
- **Lua:** protected entries, text-only loading, restricted libraries and capped
  allocation/instructions/source/reads/entities/voices. Staged reload refuses
  host mutation; failure preserves the old VM. Generational handles and explicit
  destroy/stop are exercised. Current file size and actual cached audio bytes are
  both checked; rejection releases the temporary reference. Language sandboxing
  does not claim native process isolation or hard real-time native calls.
- **Physics/jobs:** Jolt retains its independent scheduler/allocator. The exact
  upstream completion/capture-lifetime fix has a failing/passing regression and
  full TSan proof. Paused broadphase churn has a fresh-symbol reproduction and
  30,000-load regression. Normal Step and paused maintenance are both covered.
- **Evidence:** no failed 37-minute run is called a two-hour pass. The final
  Release and ASan real-hour runs have checked exits and immutable source/binary
  fingerprints. Reported stress overruns remain visible; only the separate strict
  reference capture is compared to the 2 ms budget. Payload counters and RSS are
  distinct; warmup growth is reported. Lua reload and C++ compilation are different
  module workloads, not a general speedup claim.
- **Distribution:** source bytes/licences/pins retained; private dependencies do
  not leak through installed headers/exports. Source build and relocated consumer
  pass, 72 headers compile independently, shipping ImGui checks include a positive
  control. No generated build tree, credentials or core dump is included.

All local required checks pass, including final whole-suite TSan and the focused
cached-audio follow-up across compilers/sanitizers. Raw logs and machine-readable
records are indexed in README.md. External gates remain open: Gate B, hosted
execution (billing refusal), supported-OS acceptance and review/cooling. No merge
or tag is authorized or performed; the PR remains draft.
