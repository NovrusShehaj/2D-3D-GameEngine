# Audit probe reproduction

Run from the repository root after configuring/building the Release engine.
These are isolated probes, not registered acceptance tests or implementation fixes.
The navigation link recipe follows this machine's generated
`build/release/CMakeFiles/NavigationTests.dir/link.txt`; adapt dependency paths on
another machine. The retained probe outputs came from the audited source/build
snapshot. Final snapshot hashes identify later external edits separately.

```bash
audit_probe_dir=/tmp/roadmap-review-probes
mkdir -p "$audit_probe_dir"
c++ -std=c++17 -O0 -g -pthread -Iinclude \
  .agents/evidence/roadmap-audit-2026-11-18/navigation-cancellation-probe.cpp \
  build/release/libEngine.a build/release/_deps/jolt-build/libJolt.a \
  /tmp/p10-deps/lib/libglfw3.a /usr/lib/librt.a -lm \
  /usr/lib/libGLX.so /usr/lib/libOpenGL.so -ldl \
  -o "$audit_probe_dir/navigation-cancellation-probe"
"$audit_probe_dir/navigation-cancellation-probe"
```

Expected exit **0 means the defect was reproduced**, not that production
acceptance passed: configured maxPending=1, accepted/cancelled=32, queued=32,
pending=0 and geometry owners=33. The worker gate is released and the queue drained
before shutdown. The shared geometry instance makes retained owners observable;
normal requests can each hold a different geometry payload.

```bash
c++ -std=c++17 -O0 -g -Iinclude \
  -fsanitize=undefined,float-cast-overflow -fno-omit-frame-pointer \
  .agents/evidence/roadmap-audit-2026-11-18/cluster-camera-probe.cpp \
  src/Engine/Render3D/LightClusters.cpp \
  -o "$audit_probe_dir/cluster-camera-probe"
UBSAN_OPTIONS=halt_on_error=1:print_stacktrace=1 \
  "$audit_probe_dir/cluster-camera-probe"
```

Expected exit **1 with the float-cast sanitizer diagnostic** reproduces AUD-03.
The explicit `float-cast-overflow` instrumentation is additional to the ordinary
UBSan preset. A correct implementation should reject the invalid FOV before the
numeric conversion, with a matching regression added to the maintained suite.

Fresh suite build/test commands and environments are in `verify.py`, the three
`*-commands.json` receipts and `verification-summary.json`. They used existing
configured build trees, not a fresh dependency download or a clean OS image.
