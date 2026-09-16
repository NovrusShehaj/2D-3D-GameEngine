# Production readiness audit and implementation plan

## 1. Authority, baseline, and verdict

**Planning only. All roadmap items are PENDING. Implementation requires explicit user approval. The future implementation agent is Freebuff GLM 5.3 Flash only after that approval. Freebuff was not invoked.** Hermes is to verify this saved document, return the entire plan, and stop for approval; this audit does not claim that downstream verification has occurred.

Audit dates: 2026-09-14–15, America/New_York. Verified working directory and Git root: `/home/ghost/Github/2D-3D-GameEngine`. Verified branch: `dev/production-readiness`. HEAD: `65db45e4e304cadf1297fdf6738e2596f457a891`. Initial `git status --short` was empty: no staged, modified, or untracked user files. The last-ten request returned the entire two-commit history:

- `65db45e4e304cadf1297fdf6738e2596f457a891` — Added Project Files, 2025-04-08.
- `6e500711689bba87f81a7b93f61bea9278ae6e7c` — Initial commit, 2025-04-08.

`git rev-parse --is-shallow-repository` returned `false`; `git rev-list --count HEAD` returned `2`. This is not a truncated ten-commit report. Root and branch matched, so inspection proceeded. No applicable AGENTS.md was found in the repository or inspected ancestor locations. `.cursor/` existed but contained no existing plan. There was therefore no prior plan content to preserve.

Initial inventory: **95 tracked files: 32 authored files and 63 generated files under `build/`**. The authored set totals 1,334 lines, including README and CMake. Every authored implementation, header, example, and configuration file was read with line numbers. Generated build metadata was inspected selectively for provenance and target structure; binaries were inventoried, not executed. No dependency installation, branch switch, commit, push, global configuration change, implementation edit, secret-file read, or cleanup was performed. No secret scan of content was undertaken, so this audit does not certify secret absence.

**Overall verdict: not production ready, including for a limited engine-foundation release.** Functionality is a GLFW window, clear-color example, input wrappers, and unsafe allocator experiments. Six test source files fail compiler checks independently of missing graphics dependencies. Input edge queries cannot work as implemented. Resource teardown is disconnected. Native allocator contracts admit undefined behavior. Successful compilation of three memory translation units is not runtime, integration, or release evidence.

Recommended production scope is a **single-window, single-main-thread C++17 application/input/memory foundation with an OpenGL clear-color sample**, initially targeting an explicitly verified Linux configuration. Do not market this milestone as a functioning 2D/3D renderer or portable finished engine. Existing names may be retained with a clear maturity statement. No new renderer, ECS, physics, or editor is required to make this limited scope honest. Expanding beyond it needs a separate approved product scope.

## 2. Repository reality and ownership architecture

### Build and dependencies

`CMakeLists.txt:1-52` declares GameEngine 0.1.0, CMake 3.15+, and C++17. One `Engine` library contains eight production `.cpp` files and six test `.cpp` files; one `Sandbox` executable links it. Default `add_library` behavior is static unless `BUILD_SHARED_LIBS` is supplied. No supported shared-library export policy exists. Global include directories and `${CMAKE_SOURCE_DIR}` couple consumption to a top-level build. `third_party` is referenced at line 33 but absent. OpenGL and GLFW 3.3 are required; GLM is used by the public mouse header but never discovered. `pthread` is linked unconditionally despite no engine threading code. AddressSanitizer is globally appended, including Release, without compiler/platform gating or a separate production configuration.

The tracked cache names another source root, and generated link commands place `Sandbox` at the build root, contradicting README's nested sample path. These files are historical generator output, not evidence that today's sources build. There are no package manifests, vendored libraries, submodules, install/export rules, CPack configuration, CTest registration, CI workflows, formatting policy, documentation generator, or benchmark target. Version 0.1.0 is the only release metadata. README says MIT, but no LICENSE file establishes the complete grant or attribution.

### Application, window, callbacks, and timing

`Application` stores configuration, raw `GLFWwindow*`, and an owning `unique_ptr<InputSystem>`. Construction calls global `Memory::Init`, initializes GLFW, requests OpenGL **4.6 core**, creates the window, registers callbacks, then constructs input. README instead specifies 4.3. The default destructor does not invoke `ShutdownWindow`; that private helper has no call site. `Run` invokes user Initialize, six embedded tests, event polling, user Update/Render, buffer swapping, and user Shutdown. It never updates InputSystem or releases the window/memory services. Constructor failure and exceptions in hooks have no complete rollback path. Main does not catch exceptions.

Application owns the GLFW user pointer; InputSystem callbacks recover Application and borrow its input. InputSystem replaces the application's key callback, making its key-name logging/forwarding redundant. Character, resize, and close callbacks remain on Application. InputSystem uses `glfwWindowShouldClose` as a supposed validity check; that cannot prove an arbitrary raw window pointer is alive. Its destructor skips window callback removal on a closing window and always clears the global joystick callback. Simply calling the existing teardown helper would be unsafe unless input is destroyed first: the input destructor queries its window. Multiple applications also collide through GLFW initialization/termination and global allocators. There is no thread ownership assertion, synchronization, event queue, worker pool, or asynchronous resource system.

Frame time is stored as float, starts at zero, and includes initialization/test time in the first delta. Precision degrades over long sessions; no pause/minimize policy or maximum step exists. Polling a close event can still be followed by Update/Render in the same iteration. A fixed-step simulation is absent and unnecessary for the proposed scope; define bounded variable-step behavior first.

### Input behavior and boundaries

Keyboard and Mouse have bounded state arrays and reject negative/out-of-range indices. However, their Update methods copy current to previous before comparing them. Thus the branches that would create JUST_PRESSED/JUST_RELEASED are unreachable. Application never calls InputSystem::Update, further freezing mouse deltas and gamepad state. Mouse overwrites multiple scroll callbacks, clears scroll during Update, and chooses the current OpenGL context's window for cursor mode instead of its owning window. Focus-loss recovery and initial cursor sampling are absent.

Gamepad uses fixed-size GLFW arrays with matching copy sizes and index guards; no observed memcpy size mismatch. Detection rebuilds a vector of up to 16 owning pointers. Hotplug callbacks only log; they do not update membership/count. `GetGamepad()` means joystick ID zero, not the first connected device, so Sandbox's positive count check can still throw. Re-running detection invalidates previously returned Gamepad references. Failed state retrieval can leave stale input. Per-poll name assignment is unnecessary work but not measured as a bottleneck.

Character callbacks narrow a Unicode codepoint to char. Keyboard text storage grows until explicitly cleared; AppendTextInput itself does not check enabled state or bound growth. Allocation failure there can propagate through a GLFW callback with no local exception boundary. Other callbacks catch only selected standard exceptions; window/user-pointer assumptions remain implicit. There is no parser, scripting FFI, network input, serialized document, or asset path processing. The relevant foreign boundary is GLFW's C callbacks and native handles, not a hypothetical importer attack surface.

### Memory and resource model

Allocator supplies virtual Allocate/Deallocate/Clear and size/used/peak counters. LinearAllocator owns a malloc buffer, performs bump allocation, and intentionally ignores individual deallocation. Clear resets usage but preserves peak; callers must end object lifetimes themselves. Allocation uses modulo alignment without validating zero and adds size/padding before checking capacity, permitting wraparound. Constructors rely on assertions for allocation failure, which disappear under NDEBUG.

PoolAllocator overlays free-list pointers onto malloc storage. Object alignment is ignored, slot stride is not rounded, and allocation ignores both requested size and alignment. If capacity is smaller than a slot, `numObjects - 1` underflows in construction and Clear. Odd strides can misalign free-list pointer writes; over-aligned objects have no guarantee. Deallocate writes through any supplied pointer and subtracts usage without checking ownership, boundaries, allocation state, or null. Double-free can create cycles and return the same live slot repeatedly. Both allocator classes are implicitly copyable owners, allowing double-free and use-after-free through copied backing addresses.

Memory holds two static raw pointers, allocating a 1 MiB linear region and 64 KiB pool. Repeated Init leaks previous allocations; failure during the second allocation leaves partial state. Shutdown does not null pointers, so repeated Shutdown double-deletes and getters expose dangling pointers. These defects are concrete public-API correctness risks, not proof of an exploitable remote attack. No untrusted file path reaches them in this repository.

### Graphics and absent systems

Sandbox Render only calls `glClearColor` and `glClear(GL_COLOR_BUFFER_BIT)`. There are no meshes, sprites, vertex buffers, textures, materials, shader programs/files, cameras, transforms, render queues, draw calls, GPU synchronization, or GPU resource ownership abstractions. Resize changes logical window dimensions only; framebuffer size, high-DPI scaling, viewport state, and minimized-window handling are not addressed. Full-buffer clearing alone does not demonstrate a 2D or 3D pipeline.

There are no scenes, ECS/entity IDs, hierarchy, serialization, asset/cache/path system, custom math implementation, physics, audio, scripting, editor, or persisted configuration. GLM vector use is not a custom math library. Accordingly, serialization migration, shader compilation, collision, audio latency, editor undo, and asset import security are NOT APPLICABLE to this milestone. Do not invent implementation work for absent systems merely to match README claims.

### Tests, diagnostics, and maintainability

All six test headers declare Engine-namespaced functions, but definitions are global and do not include their own declarations. Calls from Application would therefore remain unresolved even after syntax repairs; this link failure is inferred, not executed. Three tests call a nonexistent two-argument pool constructor, LinearAllocatorTest calls Reset instead of Clear, and Ref/Scope tests use nonexistent wrappers. Tests print failures and sometimes still print “passed”; they do not report failure to a runner. StressTest performs a fixed 1,000 allocations with growing pointer vectors and no clock. It is neither an exhaustion test nor a performance benchmark.

Literal TODO/FIXME/HACK searches found no authored matches. Incompleteness is instead in placeholder comments: renderer resize notification, empty gamepad handling, text update placeholder, redundant callbacks, unused ShutdownWindow, and a declared `Engine::CreateApplication` contrasted with a global sample factory. Unused includes, implicit transitive standard includes, raw-address logging, and per-frame sample printing are additional maintenance concerns. Absence of TODO tags is not completion evidence.

## 3. Health ledger and evidence limits

All commands ran from the verified root. Repository checks were read-only. Diagnostic commands used Python `subprocess.run` timeouts: 20 seconds each for tool/compiler checks and 60 seconds for configuration attempts. No command timed out. Diagnostics reside in `production-readiness-audit-nk6oi6z6/`; existing `build/` was never used as output. Full exact argument vectors, elapsed times, exit codes, and log names are in `checks-ledger.json` and `recon-ledger.json`. Missing executables have **no process exit code**, recorded as null, not fabricated code 127.

Reconnaissance commands included `pwd`, `git rev-parse --show-toplevel`, `git branch --show-current`, `git status --short`, `git log -10 --oneline`, `git log -10 --format=fuller`, `git ls-files`, line-numbered reads of all authored files, and targeted generated-build metadata reads. Identity/history/status commands succeeded. Searches returning no matches are absence observations, not test failures. Optional-path `ls` probes included nonexistent AGENTS.md and .gitignore paths; those diagnostics are not product failures.

| Check | Status / exit | Result |
| --- | --- | --- |
| `c++ --version` | PASS / 0 | GCC 15.3.1, Red Hat build 20260722; this host only. |
| `cmake --version`, `ctest --version` | BLOCKED / null each | Executables absent. |
| `pkg-config --modversion glfw3 glm gl` | FAIL / 1 | All three package metadata entries unavailable. Headers independently missing for GLFW/GLM. |
| `git ls-files --stage`, `git diff --check` | PASS / 0 each | 95 tracked entries; initial tracked diff empty. |
| Debug and Release CMake configure | BLOCKED / null each | Cannot launch CMake; exact commands below. |
| Existing full Debug/Release builds | BLOCKED / not launched | No configured fresh trees; no dependencies installed. |
| Syntax checks, all 15 translation units | 3 PASS / 0; 12 FAIL / 1 | Three memory files compile; six graphics-dependent files lack headers; six tests have implementation/API errors. |
| Memory debug-like and release-like object compilation | PASS / 0, six commands | Only three files per mode, no link/run; ASan instrumentation compiled. |
| GCC `-fanalyzer`, three memory files | PASS / 0 with warnings | Pool possible-null write and allocation-size warnings; not a safety pass. |
| Runtime tests / ASan / UBSan / leak checks | BLOCKED / not launched | No working test target or executable. No runtime sanitizer results. |
| CTest discovery | NOT RUN | CTest missing; source contains no tests registered. |
| Sandbox example smoke | BLOCKED / not launched | Fresh executable unavailable; display/context capability not probed. |
| Existing lint/format checks | NOT APPLICABLE | No configured checks; clang-format/clang-tidy/cppcheck absent. GCC warnings used instead. |
| Generated docs / package checks | NOT APPLICABLE | No docs/install/CPack targets; doxygen/cpack absent. |
| Existing benchmark | NOT APPLICABLE | No timed benchmark or target; embedded stress source fails compilation. |
| Cross-platform / GPU / controller validation | NOT RUN | No working binaries or platform matrix. |
| Secret-content scan | NOT RUN | Explicit no-secret-read constraint; filename inventory is not certification. |

The 26 primary diagnostics comprise **12 PASS, 12 FAIL, 2 BLOCKED**. Six source failures are environment-related; six are confirmed repository defects. Pool analyzer warnings include `-Wanalyzer-allocation-size` at PoolAllocator.cpp:15 and `-Wanalyzer-possible-null-dereference` at line 19 with NDEBUG. Ignored size/alignment parameters also produced warnings. Compile/analyzer success has deliberately not been promoted to functional correctness.

No performance result was measured: neither FPS, latency, throughput, peak RSS, nor allocations per frame. Suspected costs include callback/sample logging and flushing, repeated gamepad name copies, fixed array copies, startup test allocations, and free-list initialization proportional to capacity. Text buffering is the actual unbounded collection; gamepad storage is capped by GLFW IDs and stress vectors have fixed loop bounds. These distinctions must survive implementation reporting.

## 4. Implementation roadmap — all PENDING

P0 means correctness/security/data-corruption blocker. P1 is required for the limited credible release. P2 is recommended improvement. No P3 feature expansion is proposed because absent systems are outside scope. Every item below remains **PENDING**, including items with audit evidence already collected; evidence is not implementation completion.

### MEM-001 — Pool storage and deallocation contracts — P0 — PENDING

**Problem/evidence:** PoolAllocator.cpp:9-23,30-57 ignores alignment/size, underflows zero-slot counts, and accepts arbitrary frees; PoolAllocator.hpp:9-20 exposes these inputs. Compiler/analyzer logs corroborate unused parameters and a possible null write. **Impact:** out-of-bounds writes, misalignment, overlapping live allocations, counter underflow, crashes.

**Smallest change:** validate constructor arguments and allocation failure; calculate aligned stride/capacity with checked arithmetic; guarantee requested alignment or reject unsupported values. Reject oversized/incompatible Allocate requests before consuming a slot. Validate free ownership, slot boundary, and allocated state without dereferencing foreign pointers; null should be a documented no-op. Share safe free-list rebuild logic between constructor and Clear. Keep caller object destruction explicit. **Files:** PoolAllocator header/source, Allocator contract, PoolAllocatorTest.

**Prerequisites:** none; TEST-001 supplies executable coverage. **Validation/acceptance:** tests for capacities 0 and below one slot, one slot, odd sizes, alignments 0/1/pointer/max/over-aligned, SIZE_MAX arithmetic, exhaustion/reuse, null/foreign/interior/double free, Clear and counters; every invalid case fails deterministically with unchanged allocator state under Debug, NDEBUG, ASan/UBSan. No returned slot is undersized or misaligned. **Risk:** stricter behavior breaks callers relying on ignored arguments; occupancy tracking consumes bounded metadata and must be included in benchmarks.

### MEM-002 — Linear allocation arithmetic and lifetime contract — P0 — PENDING

**Problem/evidence:** LinearAllocator.cpp:8-24 uses assert-only malloc checks, modulo unvalidated alignment, and overflow-prone capacity arithmetic. **Impact:** division by zero and out-of-region pointers. **Change:** define zero-size policy, reject invalid alignment, use checked remaining-capacity subtraction and byte-pointer arithmetic, and report backing allocation failure in Release. Specify Clear invalidation and no-op Deallocate; preserve peak semantics intentionally. **Files:** Allocator.hpp, LinearAllocator header/source, LinearAllocatorTest.cpp/header.

**Prerequisites:** none. **Validation/acceptance:** exact-fit and one-byte-over requests, padding near end, multiple alignments including invalid zero/non-power-of-two, huge size, zero capacity, simulated allocation failure, and repeated Clear; returned ranges always fit the buffer and failures do not alter counters. Run sanitizers and NDEBUG tests through TEST-001. **Risk:** do not promise destruction of placement-constructed objects or arbitrary extended alignment without backing-storage support; document the supported contract.

### MEM-003 — Unique allocator ownership and memory service lifecycle — P0 — PENDING

**Problem/evidence:** allocator headers permit implicit shallow copies; Memory.cpp:8-16 overwrites owning pointers and leaves freed pointers published. **Impact:** leaks, double deletion, stale access, partial initialization. **Change:** delete copy operations on owning allocators; initially delete moves unless required. Make service initialization transactional, reject or safely tolerate repeated Init, make Shutdown idempotent, and clear published state. Use explicit unique ownership internally and define getters before Init/after Shutdown. **Files:** all memory headers, Memory.cpp, IntegrationTest and ScopeTest files.

**Prerequisites:** MEM-001, MEM-002 for construction guarantees. **Validation/acceptance:** compile-time noncopyability assertions, repeated Init/Shutdown, pre/post access, second-resource failure injection, and destruction counts; zero leaks/double frees under sanitizers and Release. **Risk:** global raw getters cannot protect pointers retained by clients; document invalidation and single-thread ownership, and reject multiple active application owners until supported.

### LIFE-001 — Application teardown and callback ownership — P0 — PENDING

**Problem/evidence:** Application.hpp:30 defaults destruction, Application.cpp:18-23 lacks rollback, 125-132 has unused teardown, 134-164 never releases resources; InputSystem.cpp:35-43 can retain callbacks to a destroyed application. **Impact:** leaks and potential dangling callback/window access in later event processing; naive teardown ordering introduces immediate use-after-free.

**Change:** establish one owner for GLFW lifetime/window and exception-safe construction. Detach callbacks and destroy input while the window is alive, then destroy window, memory service, and GLFW in a defined order. Separate user Shutdown hook from unconditional native cleanup; never call derived virtual cleanup from base destruction. Guard Run state and enforce one active application. **Files:** Application and InputSystem headers/sources, Sandbox, new ApplicationTest.cpp.

**Prerequisites:** MEM-003, TEST-001. **Validation/acceptance:** constructor failure at every acquisition, destruction without Run, normal close, repeated Run policy, throwing Initialize/Update/Render/Shutdown, and attempted second application all release each owned resource exactly once with no callback after detach. **Risk:** changing hook ordering affects clients; preserve the normal Initialize→Update/Render→Shutdown contract and document exceptional behavior.

### BUILD-001 — Reproducible target-based build — P1 — PENDING

**Problem/evidence:** CMakeLists.txt:6,9-10,31-41 globally instruments everything, misses GLM, assumes pthread, and exposes includes only within the directory. **Impact:** non-reproducible consumer builds and unsupported platform claims. **Change:** target-scoped C++17/includes/dependency linkage, explicit GLM discovery, portable Threads only if required by chosen dependency integration, remove nonexistent third_party include, and opt-in supported sanitizer settings applied at compile and link. Separate tests from Engine; choose static-library support first and reject/document shared builds until export support exists. **Files:** CMakeLists.txt; new CMakePresets.json only with documented compatible CMake version; README via DOC-001.

**Prerequisites:** none; coordinate the later TEST-001 CMake edit. **Validation/acceptance:** fresh Debug, Release with NDEBUG and no sanitizer dependency, and sanitizer builds; missing dependencies fail during configure with useful names. A separate CMake consumer can include public headers and link Engine. **Risk:** presets require a newer CMake than 3.15; retain manual commands or explicitly raise the minimum with justification. Do not silently fetch/install dependencies.

### TEST-001 — Runnable tests for the actual API — P1 — PENDING

**Problem/evidence:** all six tests fail syntax or reference absent wrappers; test headers and definitions disagree on namespace; failures are only printed; CMake embeds tests into runtime. **Impact:** default build failure and false confidence. **Change:** add a deterministic CTest runner, explicit nonzero failures that survive NDEBUG, correct pool signature/Clear calls, include each declaration header, and remove test execution from Application. Replace ScopeTest's nonexistent wrapper with ownership/lifetime regression coverage. Delete RefTest header/source: no Ref implementation or caller contract exists to preserve; do not invent a shared-pointer engine feature just for this test. Expand existing tests for MEM items and add input/application tests.

**Files:** CMake, Application.cpp, all current test files, new TestMain/InputTest/ApplicationTest files. **Prerequisites:** BUILD-001 build skeleton; regression assertions land alongside fixes. **Validation/acceptance:** CTest enumerates nonzero tests, an intentionally failing assertion makes the test process fail, memory tests run without a display, and each P0 risk has a failing-before/passing-after regression. **Risk:** test seams must isolate OS calls without changing public runtime semantics; hardware tests remain separately labeled.

### INPUT-001 — Frame input edges, deltas, and focus — P1 — PENDING

**Problem/evidence:** Keyboard.cpp:11-23 and Mouse.cpp:13-30 overwrite previous state; Application.cpp:152-160 omits input update; Mouse.cpp:47-48 overwrites scroll. **Impact:** Sandbox space events never fire, held/edge semantics are unreliable, and motion/scroll observations are wrong. **Change:** define begin-frame→poll events→finalize input→user Update order; retain held state and separate per-frame edge flags so press/release within one poll is represented. Accumulate scroll, sample initial cursor, reset transients exactly once, and release/reset on focus loss. Bind cursor mode to the input owner's window. **Files:** Application.cpp; Keyboard, Mouse, InputSystem headers/sources; InputTest.cpp; Sandbox.

**Prerequisites:** LIFE-001 callback contract, TEST-001. **Validation/acceptance:** press/hold/repeat/release, same-frame tap, invalid indices, focus loss, initial mouse position, multiple motion/scroll events, and two successive idle frames produce specified results. No edge persists beyond its frame. **Risk:** define whether IsPressed includes the first pressed frame; preserve intuitive held behavior and document enum/API changes.

### INPUT-002 — Gamepad membership and borrowed handles — P1 — PENDING

**Problem/evidence:** InputSystem.cpp:62-83 exposes sparse IDs and invalidates references on redetection; 127-132 never updates membership; Gamepad.cpp:15-25 may retain stale state; Sandbox.cpp:36-38 assumes ID zero. **Impact:** wrong devices, exceptions, stale references and controls after disconnect. **Change:** maintain stable per-ID slots for InputSystem lifetime, update connected membership/count on hotplug, expose first-connected lookup or explicit optional lookup, reset state on failed fetch/disconnect, and handle absence in Sandbox. Define borrow lifetime through InputSystem destruction. **Files:** Gamepad/InputSystem pairs, Sandbox, InputTest.

**Prerequisites:** INPUT-001, LIFE-001. **Validation/acceptance:** only ID 3 connected, multiple devices, disconnect during use, reconnect, unsupported joystick, failed fetch, invalid IDs, and retained per-ID borrow follow a deterministic contract without stale buttons. **Risk:** GLFW joystick callbacks are global; single-application scope must be enforced, not accidentally advertised as multi-window support.

### INPUT-003 — Bounded Unicode text and C callback errors — P1 — PENDING

**Problem/evidence:** Application.cpp:105-112 truncates codepoints; Keyboard.cpp:62-84 leaves an unbounded vector and accepts append while disabled. **Impact:** corrupt text, unbounded memory use, exceptions crossing callback boundaries. **Change:** choose UTF-8 or char32_t explicitly, validate Unicode scalar values, bound per-frame text with a documented overflow indicator, and consume/reset predictably. Make all registered callback boundaries contain exceptions and record a recoverable error for the application. **Files:** Keyboard and Application pairs, InputSystem.cpp, InputTest.

**Prerequisites:** INPUT-001, LIFE-001. **Validation/acceptance:** ASCII, multibyte characters, supplementary-plane codepoints, invalid scalars, disabled input, oversized bursts, and allocation-failure injection preserve valid text and bounds with no exception escaping callbacks. **Risk:** text return type may change; announce compatibility break and make truncation observable rather than silent.

### PLAT-001 — Explicit context and framebuffer contract — P1 — PENDING

**Problem/evidence:** Application.cpp:37-48 requires 4.6 while README says 4.3; config uses uint32_t dimensions passed to signed window APIs; 98-103 handles only logical size. **Impact:** startup failure, invalid sizes, misleading graphics/platform claims, future viewport errors. **Change:** choose and document a tested context baseline for the clear-only sample, validate nonzero dimensions within signed API range and monitor availability, record GLFW/context diagnostics, distinguish framebuffer from logical dimensions, initialize/update viewport, and define zero-framebuffer/minimize behavior. Keep graphics state changes in an explicit context-valid path. **Files:** Application pair, Sandbox, ApplicationTest, README.

**Prerequisites:** LIFE-001, BUILD-001. **Validation/acceptance:** supported context launch, unsupported-context failure, invalid size, resize, minimize/restore, fullscreen failure, and high-DPI framebuffer checks; no division by zero or GL calls after context teardown. **Risk:** lowering requested GL version is a compatibility choice, not proof of rendering capability. Windows/macOS remain unverified until tested separately.

### TIME-001 — Defined run-loop timing and exit behavior — P1 — PENDING

**Problem/evidence:** Application.cpp:134-163 uses float time with zero initial baseline, embedded startup tests, and updates after close polling; Sandbox.cpp:45-54 calls frame count FPS without dividing by elapsed time. **Impact:** bad first step, long-session precision loss, misleading measurements. **Change:** initialize a double-precision baseline immediately before the loop; define finite, nonnegative capped variable deltas and pause policy; stop after a close event before another update/render. Correct sample FPS as frames/elapsed seconds and avoid static state shared across runs. **Files:** Application pair, Sandbox, ApplicationTest.

**Prerequisites:** TEST-001, INPUT-001. **Validation/acceptance:** injected clock covers first frame, long uptime, large stalls, zero elapsed time, pause/resume, and close during poll; hooks receive bounded deltas in defined order. **Risk:** capping drops elapsed simulation time; document that no fixed-step determinism is provided.

### PERF-001 — Measured foundation baselines — P1 — PENDING

**Problem/evidence:** StressTest.cpp:11-43 measures nothing; Sandbox's FPS is inaccurate; no current timing data exists. **Impact:** release claims cannot distinguish regressions from speculation. **Change:** add an optional benchmark executable separate from correctness tests. Measure allocator allocation/free/Clear at multiple capacities/alignments and exhaustion, input idle/event-burst frame costs, and repeated application startup/shutdown. Preallocate harness bookkeeping, warm up, consume outputs to prevent optimization, and report compiler/build/CPU/OS/context/vsync/sample counts with medians and p95. **Files:** new benchmarks/FoundationBench.cpp, docs/performance.md, CMake; existing StressTest gains meaningful correctness stress under TEST-001.

**Prerequisites:** MEM-001/002/003, INPUT-001/002, TIME-001, BUILD-001. **Validation/acceptance:** at least five repeat runs, Release uninstrumented CPU results and separate sanitizer correctness, raw samples retained in CI artifacts, zero steady-state allocations in allocator Allocate/Deallocate, bounded text memory, and 100 lifecycle cycles without growing live resources. **Risk:** avoid universal FPS promises; flag >10% median or >20% p95 regression on the same controlled runner for investigation, not across unrelated hosts.

### CI-001 — Continuous release evidence — P1 — PENDING

**Problem/evidence:** no workflow or registered test system; tracked objects hide source failures. **Impact:** regressions survive until users build. **Change:** create Linux CI for fresh Debug/Release and supported ASan/UBSan, dependency provisioning documented in CI only after implementation approval, headless unit tests and separately labeled graphics smoke. Bound jobs/tests and upload failure logs plus benchmark evidence. Use least repository permissions and reviewed action versions. **Files:** new .github/workflows/ci.yml, CMake, docs/development.md.

**Prerequisites:** BUILD-001, TEST-001, MEM-001, MEM-002, MEM-003, LIFE-001, PLAT-001. **Validation/acceptance:** PR checks fail on compile/test errors and zero discovered tests; Release is actually NDEBUG; smoke exits itself within a frame limit and missing graphics infrastructure is reported blocked, never passed. **Risk:** virtual-display graphics does not establish physical GPU or other OS support; add those gates only when corresponding support is claimed.

### REL-001 — Limited distribution, version, and licensing — P1 — PENDING

**Problem/evidence:** CMake version 0.1.0 only; no install/export/package rules or license text; README's MIT line is insufficient release documentation. **Impact:** unusable consumer distribution and unclear redistribution basis. **Change:** define a source-release contract first, excluding generated/private files, record tool/dependency versions, and add minimal install/export rules plus a relocated consumer check if distributing Engine as a library. Resolve intended licensing/attribution with the owner; add LICENSE only from confirmed terms. Record verified platforms and limitations in release notes. **Files:** CMakeLists.txt, new cmake/EngineConfig.cmake.in, docs/release.md, LICENSE conditional on owner confirmation.

**Prerequisites:** BUILD-001, CI-001, REPO-001; coordinate documentation drafting without making DOC-001 completion a dependency. **Validation/acceptance:** clean source archive configures/tests; staged library install can be consumed from a different directory; no absolute source paths in exported usage requirements; confirmed license and dependency notices accompany release. **Risk:** license confirmation is a future required decision, not permission to invent ownership or publish now. No signing/installer infrastructure required for this source/library milestone.

### DOC-001 — Honest root README and development instructions — P1 — PENDING

**Problem/evidence:** README:3-10 claims absent rendering/ECS/math/assets, line 15 conflicts with context requirement, line 27 gives wrong executable path, lines 39-54 show an obsolete Application API. **Impact:** users cannot evaluate maturity or reproduce usage. **Change:** preserve useful project identity, C++17/CMake/GLFW information and sample intent; rewrite claims around actual scope, verified platforms versus untested ones, GLM and graphics prerequisites, exact fresh build/run/test commands, repository structure, minimal derived-Application usage, architecture/ownership, contribution workflow, known errors/limitations, and established licensing. Explicitly state 2D/3D drawing is absent. Link validation and release guidance. **Files:** README.md, new docs/development.md and docs/release.md.

**Prerequisites:** initial draft can start independently; final requires BUILD-001, TEST-001, PLAT-001, REL-001 licensing outcome. **Validation/acceptance:** every capability maps to code/test evidence; every command is exercised from a clean checkout; no unsupported platform or MIT grant is presented as verified. **Risk:** preserve useful content without retaining misleading promises or obsolete snippets.

### REPO-001 — Correct root ignores and generated-file tracking — P1 — PENDING

**Problem/evidence:** no .gitignore; 63 tracked build outputs contain machine-specific cache paths, object files, and compiler probe binaries. **Impact:** stale build reuse, noisy diffs and accidental artifact distribution. **Change:** create root .gitignore for actual build directories/CMake cache and output, audit diagnostic directories, object/library/executable outputs, selected local IDE caches, logs/temp files, and local-secret filename patterns. Preserve source/config files, intentional IDE settings, and the audit plan. Untrack the exact generated paths listed below using index-only removal after approval, leaving local files intact. **Files:** .gitignore and the 63 tracked build entries.

**Prerequisites:** none; coordinate REL-001 archive validation. **Validation/acceptance:** `git check-ignore` confirms representative generated/local paths are ignored while CMakeLists, presets, .github, headers, sources, sample and plan remain visible; `git ls-files build` is empty after implementation, and clean builds introduce no tracked changes. **Risk:** ignores do not remove existing tracked files or historical content. Do not erase history, perform destructive cleanup, or hide all .cursor/.vscode configuration indiscriminately.

### API-001 — Public contract and dependency hygiene — P2 — PENDING

**Problem/evidence:** Application.hpp:70 declares an Engine factory but Sandbox.cpp:65 defines a global one; InputSystem.hpp:31 relies on Keyboard's vector include; public types pull GLFW/GLM transitively. **Impact:** confusing extension points and fragile include order. **Change:** align the factory declaration/definition or keep the sample factory local with no unused engine declaration; add direct standard includes, explicit borrowed-handle/thread/lifetime documentation, and const accessors where meaningful. Avoid a wholesale platform abstraction rewrite. **Files:** Application, InputSystem, Keyboard, Mouse, Gamepad headers; Sandbox; docs/development.md.

**Prerequisites:** LIFE-001, INPUT-001, INPUT-002, INPUT-003. **Validation/acceptance:** each public header compiles as the first include, external consumer links, factory symbol has exactly the documented namespace, and public method comments explain invalid-state behavior. **Risk:** namespace changes affect downstream callers; this prototype has no observed external consumers, but release notes should identify breaks.

### QUAL-001 — Focused warnings, logging, and redundant code — P2 — PENDING

**Problem/evidence:** compiler flags expose ignored parameters; Application key callback is replaced; InputSystem/Sandbox log through iostreams in callback/frame paths; unused includes and empty sample branches remain. **Impact:** warnings obscure real defects, verbose logging can block event processing, and examples imply unfinished behavior. **Change:** add a small formatting/warning policy, remove obsolete callback duplication and unused includes, use deliberate unnamed parameters for intentional no-ops, and make diagnostic logging configurable without raw window addresses by default. Remove empty handling claims or explain them as example limitations. **Files:** new .clang-format, CMake, existing core/input/sample sources, docs/development.md.

**Prerequisites:** BUILD-001, LIFE-001, INPUT-001, INPUT-002, INPUT-003. **Validation/acceptance:** agreed warnings are clean on supported compiler; formatter check is reproducible; default idle sample produces bounded output, while initialization failures remain actionable. **Risk:** do not enforce blanket warnings-as-errors on third-party headers or introduce an unnecessary logging dependency; measure logging cost under PERF-001 before further optimization.


## 5. Complete file-by-file implementation map

This map covers every current tracked path and every proposed new authored path. Actions are **future**, except creation of this audit plan. DELETE for generated build entries means removal from version control only, preserving local bytes; it is not filesystem cleanup. No RENAME is proposed. RefTest deletion is justified in TEST-001 by its nonexistent API; useful ownership coverage moves into the retained ScopeTest. No other authored file deletion is proposed. Roadmap item details above supply acceptance criteria for each row.

| Exact path | Action | IDs | Purpose / major changes |
| --- | --- | --- | --- |
| `CMakeLists.txt` | MODIFY | BUILD-001, TEST-001, PERF-001, CI-001, REL-001, QUAL-001 | Dependencies, isolated tests/benchmarks, sanitizer modes, exports and warnings. |
| `README.md` | MODIFY | DOC-001 | Preserve useful identity; replace unsupported claims and stale commands. |
| `include/Engine/Core/Application.hpp` | MODIFY | LIFE-001, TIME-001, PLAT-001, API-001 | Ownership, timing/framebuffer contracts, direct includes, factory. |
| `include/Engine/Input/Gamepad.hpp` | MODIFY | INPUT-002, API-001 | Stable device identity and absence contract. |
| `include/Engine/Input/InputSystem.hpp` | MODIFY | LIFE-001, INPUT-001, INPUT-002, API-001 | Borrow/lifetime contract, frame phases, stable device slots. |
| `include/Engine/Input/Keyboard.hpp` | MODIFY | INPUT-001, INPUT-003, API-001 | Held/edge state and bounded Unicode API. |
| `include/Engine/Input/Mouse.hpp` | MODIFY | INPUT-001, API-001 | Owned-window association and frame delta contract. |
| `include/Engine/Memory/Allocator.hpp` | MODIFY | MEM-001, MEM-002, MEM-003 | Allocation/clear/ownership contracts and counters. |
| `include/Engine/Memory/LinearAllocator.hpp` | MODIFY | MEM-002, MEM-003 | Noncopyable ownership and explicit reset semantics. |
| `include/Engine/Memory/Memory.hpp` | MODIFY | MEM-003 | Service ownership and invalid-state access. |
| `include/Engine/Memory/PoolAllocator.hpp` | MODIFY | MEM-001, MEM-003 | Aligned stride, bounded occupancy metadata, unique owner. |
| `include/Engine/Tests/IntegrationTest.hpp` | MODIFY | TEST-001, MEM-003 | Runner-compatible declarations. |
| `include/Engine/Tests/LinearAllocatorTest.hpp` | MODIFY | TEST-001, MEM-002 | Runner-compatible declarations. |
| `include/Engine/Tests/PoolAllocatorTest.hpp` | MODIFY | TEST-001, MEM-001 | Runner-compatible declarations. |
| `include/Engine/Tests/RefTest.hpp` | DELETE | TEST-001 | Remove unsupported Ref wrapper test; no real implementation exists. |
| `include/Engine/Tests/ScopeTest.hpp` | MODIFY | TEST-001, MEM-003 | Runner-compatible declarations. |
| `include/Engine/Tests/StressTest.hpp` | MODIFY | TEST-001, PERF-001 | Runner-compatible declarations. |
| `samples/Sandbox/main.cpp` | MODIFY | LIFE-001, INPUT-001, INPUT-002, TIME-001, PLAT-001, CI-001, API-001, QUAL-001 | Exception reporting, real input/FPS example and bounded smoke mode. |
| `src/Engine/Core/Application.cpp` | MODIFY | LIFE-001, INPUT-001, INPUT-003, TIME-001, PLAT-001, TEST-001, QUAL-001 | Cleanup, callback ordering, frame loop, context diagnostics; remove embedded tests. |
| `src/Engine/Input/Gamepad.cpp` | MODIFY | INPUT-002, QUAL-001 | Reset failed state and connection transitions. |
| `src/Engine/Input/InputSystem.cpp` | MODIFY | LIFE-001, INPUT-001, INPUT-002, INPUT-003, QUAL-001 | Safe detach, device updates, callback boundaries and logging. |
| `src/Engine/Input/Keyboard.cpp` | MODIFY | INPUT-001, INPUT-003, QUAL-001 | Correct transitions, text bounds and consumption. |
| `src/Engine/Input/Mouse.cpp` | MODIFY | INPUT-001, QUAL-001 | Edges, accumulated scroll, focus/cursor behavior. |
| `src/Engine/Memory/LinearAllocator.cpp` | MODIFY | MEM-002 | Checked arithmetic and Release allocation failures. |
| `src/Engine/Memory/Memory.cpp` | MODIFY | MEM-003 | Transactional Init and idempotent Shutdown. |
| `src/Engine/Memory/PoolAllocator.cpp` | MODIFY | MEM-001 | Safe initialization, allocation validation and free validation. |
| `src/Engine/Tests/IntegrationTest.cpp` | MODIFY | TEST-001, MEM-003 | Service reinitialization, rollback and cross-allocator lifetime. |
| `src/Engine/Tests/LinearAllocatorTest.cpp` | MODIFY | TEST-001, MEM-002 | Exact limits, alignment, overflow and Clear. |
| `src/Engine/Tests/PoolAllocatorTest.cpp` | MODIFY | TEST-001, MEM-001 | Constructor bounds, alignment, exhaustion and invalid frees. |
| `src/Engine/Tests/RefTest.cpp` | DELETE | TEST-001 | Remove unsupported Ref wrapper test; no real implementation exists. |
| `src/Engine/Tests/ScopeTest.cpp` | MODIFY | TEST-001, MEM-003 | Actual owning allocator destruction/noncopyability coverage. |
| `src/Engine/Tests/StressTest.cpp` | MODIFY | TEST-001, PERF-001 | Bounded randomized reuse/exhaustion correctness; keep timing separate. |
| `build/CMakeCache.txt` | DELETE | REPO-001 | Generated; index-only. |
| `build/CMakeFiles/4.0.0/CMakeCXXCompiler.cmake` | DELETE | REPO-001 | Generated; index-only. |
| `build/CMakeFiles/4.0.0/CMakeDetermineCompilerABI_CXX.bin` | DELETE | REPO-001 | Generated; index-only. |
| `build/CMakeFiles/4.0.0/CMakeSystem.cmake` | DELETE | REPO-001 | Generated; index-only. |
| `build/CMakeFiles/4.0.0/CompilerIdCXX/CMakeCXXCompilerId.cpp` | DELETE | REPO-001 | Generated; index-only. |
| `build/CMakeFiles/4.0.0/CompilerIdCXX/a.out` | DELETE | REPO-001 | Generated; index-only. |
| `build/CMakeFiles/CMakeConfigureLog.yaml` | DELETE | REPO-001 | Generated; index-only. |
| `build/CMakeFiles/CMakeDirectoryInformation.cmake` | DELETE | REPO-001 | Generated; index-only. |
| `build/CMakeFiles/Engine.dir/DependInfo.cmake` | DELETE | REPO-001 | Generated; index-only. |
| `build/CMakeFiles/Engine.dir/build.make` | DELETE | REPO-001 | Generated; index-only. |
| `build/CMakeFiles/Engine.dir/cmake_clean.cmake` | DELETE | REPO-001 | Generated; index-only. |
| `build/CMakeFiles/Engine.dir/cmake_clean_target.cmake` | DELETE | REPO-001 | Generated; index-only. |
| `build/CMakeFiles/Engine.dir/compiler_depend.internal` | DELETE | REPO-001 | Generated; index-only. |
| `build/CMakeFiles/Engine.dir/compiler_depend.make` | DELETE | REPO-001 | Generated; index-only. |
| `build/CMakeFiles/Engine.dir/compiler_depend.ts` | DELETE | REPO-001 | Generated; index-only. |
| `build/CMakeFiles/Engine.dir/depend.make` | DELETE | REPO-001 | Generated; index-only. |
| `build/CMakeFiles/Engine.dir/flags.make` | DELETE | REPO-001 | Generated; index-only. |
| `build/CMakeFiles/Engine.dir/link.txt` | DELETE | REPO-001 | Generated; index-only. |
| `build/CMakeFiles/Engine.dir/progress.make` | DELETE | REPO-001 | Generated; index-only. |
| `build/CMakeFiles/Engine.dir/src/Engine/Core/Application.cpp.o` | DELETE | REPO-001 | Generated; index-only. |
| `build/CMakeFiles/Engine.dir/src/Engine/Core/Application.cpp.o.d` | DELETE | REPO-001 | Generated; index-only. |
| `build/CMakeFiles/Engine.dir/src/Engine/Input/Gamepad.cpp.o` | DELETE | REPO-001 | Generated; index-only. |
| `build/CMakeFiles/Engine.dir/src/Engine/Input/Gamepad.cpp.o.d` | DELETE | REPO-001 | Generated; index-only. |
| `build/CMakeFiles/Engine.dir/src/Engine/Input/InputSystem.cpp.o` | DELETE | REPO-001 | Generated; index-only. |
| `build/CMakeFiles/Engine.dir/src/Engine/Input/InputSystem.cpp.o.d` | DELETE | REPO-001 | Generated; index-only. |
| `build/CMakeFiles/Engine.dir/src/Engine/Input/Keyboard.cpp.o` | DELETE | REPO-001 | Generated; index-only. |
| `build/CMakeFiles/Engine.dir/src/Engine/Input/Keyboard.cpp.o.d` | DELETE | REPO-001 | Generated; index-only. |
| `build/CMakeFiles/Engine.dir/src/Engine/Input/Mouse.cpp.o` | DELETE | REPO-001 | Generated; index-only. |
| `build/CMakeFiles/Engine.dir/src/Engine/Input/Mouse.cpp.o.d` | DELETE | REPO-001 | Generated; index-only. |
| `build/CMakeFiles/Engine.dir/src/Engine/Memory/LinearAllocator.cpp.o` | DELETE | REPO-001 | Generated; index-only. |
| `build/CMakeFiles/Engine.dir/src/Engine/Memory/LinearAllocator.cpp.o.d` | DELETE | REPO-001 | Generated; index-only. |
| `build/CMakeFiles/Engine.dir/src/Engine/Memory/Memory.cpp.o` | DELETE | REPO-001 | Generated; index-only. |
| `build/CMakeFiles/Engine.dir/src/Engine/Memory/Memory.cpp.o.d` | DELETE | REPO-001 | Generated; index-only. |
| `build/CMakeFiles/Engine.dir/src/Engine/Memory/PoolAllocator.cpp.o` | DELETE | REPO-001 | Generated; index-only. |
| `build/CMakeFiles/Engine.dir/src/Engine/Memory/PoolAllocator.cpp.o.d` | DELETE | REPO-001 | Generated; index-only. |
| `build/CMakeFiles/Engine.dir/src/Engine/Tests/IntegrationTest.cpp.o.d` | DELETE | REPO-001 | Generated; index-only. |
| `build/CMakeFiles/InstallScripts.json` | DELETE | REPO-001 | Generated; index-only. |
| `build/CMakeFiles/Makefile.cmake` | DELETE | REPO-001 | Generated; index-only. |
| `build/CMakeFiles/Makefile2` | DELETE | REPO-001 | Generated; index-only. |
| `build/CMakeFiles/Progress/1` | DELETE | REPO-001 | Generated; index-only. |
| `build/CMakeFiles/Progress/2` | DELETE | REPO-001 | Generated; index-only. |
| `build/CMakeFiles/Progress/3` | DELETE | REPO-001 | Generated; index-only. |
| `build/CMakeFiles/Progress/4` | DELETE | REPO-001 | Generated; index-only. |
| `build/CMakeFiles/Progress/5` | DELETE | REPO-001 | Generated; index-only. |
| `build/CMakeFiles/Progress/6` | DELETE | REPO-001 | Generated; index-only. |
| `build/CMakeFiles/Progress/7` | DELETE | REPO-001 | Generated; index-only. |
| `build/CMakeFiles/Progress/8` | DELETE | REPO-001 | Generated; index-only. |
| `build/CMakeFiles/Progress/9` | DELETE | REPO-001 | Generated; index-only. |
| `build/CMakeFiles/Progress/count.txt` | DELETE | REPO-001 | Generated; index-only. |
| `build/CMakeFiles/Sandbox.dir/DependInfo.cmake` | DELETE | REPO-001 | Generated; index-only. |
| `build/CMakeFiles/Sandbox.dir/build.make` | DELETE | REPO-001 | Generated; index-only. |
| `build/CMakeFiles/Sandbox.dir/cmake_clean.cmake` | DELETE | REPO-001 | Generated; index-only. |
| `build/CMakeFiles/Sandbox.dir/compiler_depend.make` | DELETE | REPO-001 | Generated; index-only. |
| `build/CMakeFiles/Sandbox.dir/compiler_depend.ts` | DELETE | REPO-001 | Generated; index-only. |
| `build/CMakeFiles/Sandbox.dir/depend.make` | DELETE | REPO-001 | Generated; index-only. |
| `build/CMakeFiles/Sandbox.dir/flags.make` | DELETE | REPO-001 | Generated; index-only. |
| `build/CMakeFiles/Sandbox.dir/link.txt` | DELETE | REPO-001 | Generated; index-only. |
| `build/CMakeFiles/Sandbox.dir/progress.make` | DELETE | REPO-001 | Generated; index-only. |
| `build/CMakeFiles/TargetDirectories.txt` | DELETE | REPO-001 | Generated; index-only. |
| `build/CMakeFiles/cmake.check_cache` | DELETE | REPO-001 | Generated; index-only. |
| `build/CMakeFiles/progress.marks` | DELETE | REPO-001 | Generated; index-only. |
| `build/Makefile` | DELETE | REPO-001 | Generated; index-only. |
| `build/cmake_install.cmake` | DELETE | REPO-001 | Generated; index-only. |
| `.gitignore` | CREATE | REPO-001 | Targeted generated/cache/IDE/local-secret/log/temp exclusions. |
| `CMakePresets.json` | CREATE | BUILD-001 | Reproducible supported configuration presets; compatible minimum documented. |
| `src/Engine/Tests/TestMain.cpp` | CREATE | TEST-001 | Headless runner with nonzero failures and selectable cases. |
| `src/Engine/Tests/InputTest.cpp` | CREATE | TEST-001, INPUT-001, INPUT-002, INPUT-003 | Deterministic input and callback-boundary regressions. |
| `src/Engine/Tests/ApplicationTest.cpp` | CREATE | TEST-001, LIFE-001, TIME-001, PLAT-001 | Injected platform/clock failures, ownership and graphics smoke tests. |
| `benchmarks/FoundationBench.cpp` | CREATE | PERF-001 | Controlled allocator/input/lifecycle benchmark harness. |
| `docs/performance.md` | CREATE | PERF-001 | Methodology, measured baselines and regression budgets. |
| `.github/workflows/ci.yml` | CREATE | CI-001 | Bounded build/test/sanitizer/smoke evidence. |
| `cmake/EngineConfig.cmake.in` | CREATE | REL-001 | Relocatable installed CMake package and dependencies. |
| `docs/development.md` | CREATE | DOC-001, API-001, CI-001, QUAL-001 | Architecture, contributor checks and public contracts. |
| `docs/release.md` | CREATE | REL-001, DOC-001 | Scope, supported configurations and release checklist. |
| `LICENSE` | CREATE | REL-001 | Conditional: confirmed owner-approved license text and attribution. |
| `.clang-format` | CREATE | QUAL-001 | Small reproducible C++ formatting policy. |
| `.cursor/production-readiness-plan.md` | CREATE | All roadmap IDs | This audit record; preserve evidence and track future approved implementation. |


Diagnostic outputs are audit artifacts, not roadmap source additions. Preserve or archive them during review; their future ignore pattern is covered by REPO-001. No proposed packaging should include their object files.

## 6. Dependency-aware implementation sequence

1. **Approval gate:** Hermes verifies and returns the full saved plan; stop. Only explicit user approval authorizes Freebuff GLM 5.3 Flash implementation. Reverify root/branch/HEAD/status before edits and preserve intervening user work. Do not treat this sequence as permission to execute now.
2. **Build/test foundation:** implement BUILD-001 wiring, then TEST-001 runner and corrected API/namespace usage. Keep tests visibly failing for unresolved defects. Removing tests from Engine alone does not establish readiness. CMake edits have one serial owner.
3. **Memory safety:** MEM-001 and MEM-002 can be implemented independently once the shared Allocator contract is agreed. Then MEM-003 integrates ownership/service behavior. Add the relevant tests with each change; finish TEST-001 coverage as fixes land.
4. **Runtime safety:** LIFE-001 follows service lifetime work. Then INPUT-001 fixes frame/event ordering. INPUT-002 and INPUT-003 can proceed independently after frame contracts settle, but shared InputSystem/Application edits need serial integration. PLAT-001 can develop after LIFE-001; TIME-001 after INPUT-001. Coordinate Application.cpp changes, not competing edits to the same file.
5. **Independent repository/document work:** REPO-001 and DOC-001 drafting can run beside source work. Verify ignores before index-only untracking. No deletion of local build output. API-001 and QUAL-001 follow stabilized contracts; their P2 status does not excuse an unfixed P0/P1 defect discovered during cleanup.
6. **Evidence and release:** CI-001 follows working tests/platform startup; PERF-001 follows corrected runtime/memory behavior. REL-001 follows build/CI/repository hygiene; finish DOC-001 after licensing and supported-platform evidence. Archive and consumer tests are serial final integration checks. Documentation drafting is not a circular prerequisite on packaging completion.

“Parallel” above means safe future task separation, not authorization to invoke agents during this audit. Use small reviewable changes, one concern per commit if commits are later authorized, and preserve regression evidence. Revisit priorities if tests expose additional corruption paths; never mark a P0 resolved solely because an assertion suppresses the observed crash.

## 7. Validation strategy and measurable release gates

**Required correctness:** zero open P0; all P1 items complete for the declared scope. Each fix must carry meaningful tests from its acceptance criteria, including invalid inputs and failure injection. Headless memory/input suites must discover tests and exit nonzero on failure in Debug and NDEBUG Release. Sanitizer runs must have zero unresolved address, undefined-behavior, or engine-owned leak findings. Inspect allocator alignment/overflow reasoning as well as sanitizer results: finite dynamic coverage is not a proof over size_t inputs.

**Build/consumption:** from a fresh tree, run CMake configure/build for Debug, ordinary Release, and supported ASan+UBSan configurations with declared dependencies. Suggested implementation gates use `cmake -S . -B <fresh-dir> -DCMAKE_BUILD_TYPE=<mode>`, `cmake --build <fresh-dir> --parallel 2`, and `ctest --test-dir <fresh-dir> --output-on-failure`; sanitizer option names must match the implemented configuration. Bound configuration to 120 seconds, build to 10 minutes, individual unit tests to 30 seconds, and full suite to five minutes. Those are future commands, not completed audit results. Compile every public header independently and build a separate relocated package consumer. No hidden dependency on the old build directory, implicit includes, or ASan runtime in ordinary Release.

**Integration/lifetimes:** deterministic tests must cover startup failure at each acquisition point, shutdown without Run, close events, exceptions in every hook, repeated initialization policy, callback detach order, invalid gamepad IDs/hotplug, Unicode limits, and overflow/alignment/free misuse. Perform 100 application lifecycle cycles without increased live engine resources and a self-terminating 120-frame clear-color smoke within 30 seconds. Manually verify resize/high-DPI, minimize/restore, focus, text, and controller reconnect on the claimed supported configuration. Hardware-unavailable checks stay BLOCKED and corresponding support remains undocumented as verified.

**Performance:** produce repeatable measured CPU/memory baselines under PERF-001, with five or more runs and environment metadata. Record allocation throughput, p95 input/frame cost, allocator peak usage, startup/shutdown time and live-resource counts. Vsync-on end-to-end frame pacing and vsync-off CPU timing must be separate. Do not call a clear-only loop a 2D/3D rendering benchmark. Investigate same-runner >10% median or >20% p95 regressions; permit justified tradeoffs only when documented. No arbitrary 60-FPS readiness claim.

**Distribution/documentation:** CI passes required jobs, Release artifacts reproduce from clean source, package consumers work outside the source tree, and dependency/license terms are established. README commands are executed exactly and capabilities/support match evidence. Correct .gitignore preserves authored source/configuration while generated artifacts are untracked. Release inventory has no tracked generated files or local-secret filenames; any content-based secret clearance requires a separately permitted process that does not disclose values. This audit's no-secret-read restriction means that gate is currently unverified. Do not publish until an authorized process resolves it.

**Limitations:** document single-window/main-thread ownership, allocator object-lifetime responsibilities, bounded text policy, actual graphics-context baseline, tested OS/compiler/dependencies, and absence of rendering/ECS/assets/math/physics/audio/scripting/editor. P2 improvements may be deferred explicitly with owners/reasons; no P3 feature is a release gate. Completing compilation, CI wiring, or documentation alone is insufficient: release requires the combined functional, failure-path, lifecycle, distribution and measured-baseline evidence above.

## 8. Exact diagnostic command appendix

Actual commands below run from the root; corresponding logs are `<check>.log` in the diagnostic directory. All have a 20-second timeout except configure checks (60 seconds). `null` means the executable could not launch. Full elapsed times are in checks-ledger.json. See section 3 for diagnostics and scope limits.

| Check | Status | Exit | Exact command |
| --- | --- | --- | --- |
| configure-debug | BLOCKED | null | `cmake -S . -B /home/ghost/Github/2D-3D-GameEngine/production-readiness-audit-nk6oi6z6/debug -DCMAKE_BUILD_TYPE=Debug` |
| configure-release | BLOCKED | null | `cmake -S . -B /home/ghost/Github/2D-3D-GameEngine/production-readiness-audit-nk6oi6z6/release -DCMAKE_BUILD_TYPE=Release` |
| syntax-Application | FAIL | 1 | `c++ -std=c++17 -Wall -Wextra -Wpedantic -Wconversion -Wsign-conversion -Iinclude -fsyntax-only src/Engine/Core/Application.cpp` |
| syntax-Gamepad | FAIL | 1 | `c++ -std=c++17 -Wall -Wextra -Wpedantic -Wconversion -Wsign-conversion -Iinclude -fsyntax-only src/Engine/Input/Gamepad.cpp` |
| syntax-InputSystem | FAIL | 1 | `c++ -std=c++17 -Wall -Wextra -Wpedantic -Wconversion -Wsign-conversion -Iinclude -fsyntax-only src/Engine/Input/InputSystem.cpp` |
| syntax-Keyboard | FAIL | 1 | `c++ -std=c++17 -Wall -Wextra -Wpedantic -Wconversion -Wsign-conversion -Iinclude -fsyntax-only src/Engine/Input/Keyboard.cpp` |
| syntax-Mouse | FAIL | 1 | `c++ -std=c++17 -Wall -Wextra -Wpedantic -Wconversion -Wsign-conversion -Iinclude -fsyntax-only src/Engine/Input/Mouse.cpp` |
| syntax-LinearAllocator | PASS | 0 | `c++ -std=c++17 -Wall -Wextra -Wpedantic -Wconversion -Wsign-conversion -Iinclude -fsyntax-only src/Engine/Memory/LinearAllocator.cpp` |
| syntax-Memory | PASS | 0 | `c++ -std=c++17 -Wall -Wextra -Wpedantic -Wconversion -Wsign-conversion -Iinclude -fsyntax-only src/Engine/Memory/Memory.cpp` |
| syntax-PoolAllocator | PASS | 0 | `c++ -std=c++17 -Wall -Wextra -Wpedantic -Wconversion -Wsign-conversion -Iinclude -fsyntax-only src/Engine/Memory/PoolAllocator.cpp` |
| syntax-IntegrationTest | FAIL | 1 | `c++ -std=c++17 -Wall -Wextra -Wpedantic -Wconversion -Wsign-conversion -Iinclude -fsyntax-only src/Engine/Tests/IntegrationTest.cpp` |
| syntax-LinearAllocatorTest | FAIL | 1 | `c++ -std=c++17 -Wall -Wextra -Wpedantic -Wconversion -Wsign-conversion -Iinclude -fsyntax-only src/Engine/Tests/LinearAllocatorTest.cpp` |
| syntax-PoolAllocatorTest | FAIL | 1 | `c++ -std=c++17 -Wall -Wextra -Wpedantic -Wconversion -Wsign-conversion -Iinclude -fsyntax-only src/Engine/Tests/PoolAllocatorTest.cpp` |
| syntax-RefTest | FAIL | 1 | `c++ -std=c++17 -Wall -Wextra -Wpedantic -Wconversion -Wsign-conversion -Iinclude -fsyntax-only src/Engine/Tests/RefTest.cpp` |
| syntax-ScopeTest | FAIL | 1 | `c++ -std=c++17 -Wall -Wextra -Wpedantic -Wconversion -Wsign-conversion -Iinclude -fsyntax-only src/Engine/Tests/ScopeTest.cpp` |
| syntax-StressTest | FAIL | 1 | `c++ -std=c++17 -Wall -Wextra -Wpedantic -Wconversion -Wsign-conversion -Iinclude -fsyntax-only src/Engine/Tests/StressTest.cpp` |
| syntax-main | FAIL | 1 | `c++ -std=c++17 -Wall -Wextra -Wpedantic -Wconversion -Wsign-conversion -Iinclude -fsyntax-only samples/Sandbox/main.cpp` |
| debug-LinearAllocator | PASS | 0 | `c++ -std=c++17 -Iinclude -O0 -g -fsanitize=address -c src/Engine/Memory/LinearAllocator.cpp -o /home/ghost/Github/2D-3D-GameEngine/production-readiness-audit-nk6oi6z6/debug-LinearAllocator.o` |
| debug-Memory | PASS | 0 | `c++ -std=c++17 -Iinclude -O0 -g -fsanitize=address -c src/Engine/Memory/Memory.cpp -o /home/ghost/Github/2D-3D-GameEngine/production-readiness-audit-nk6oi6z6/debug-Memory.o` |
| debug-PoolAllocator | PASS | 0 | `c++ -std=c++17 -Iinclude -O0 -g -fsanitize=address -c src/Engine/Memory/PoolAllocator.cpp -o /home/ghost/Github/2D-3D-GameEngine/production-readiness-audit-nk6oi6z6/debug-PoolAllocator.o` |
| release-LinearAllocator | PASS | 0 | `c++ -std=c++17 -Iinclude -O3 -DNDEBUG -fsanitize=address -c src/Engine/Memory/LinearAllocator.cpp -o /home/ghost/Github/2D-3D-GameEngine/production-readiness-audit-nk6oi6z6/release-LinearAllocator.o` |
| release-Memory | PASS | 0 | `c++ -std=c++17 -Iinclude -O3 -DNDEBUG -fsanitize=address -c src/Engine/Memory/Memory.cpp -o /home/ghost/Github/2D-3D-GameEngine/production-readiness-audit-nk6oi6z6/release-Memory.o` |
| release-PoolAllocator | PASS | 0 | `c++ -std=c++17 -Iinclude -O3 -DNDEBUG -fsanitize=address -c src/Engine/Memory/PoolAllocator.cpp -o /home/ghost/Github/2D-3D-GameEngine/production-readiness-audit-nk6oi6z6/release-PoolAllocator.o` |
| analyzer-LinearAllocator | PASS | 0 | `c++ -std=c++17 -O0 -DNDEBUG -Wall -Wextra -fanalyzer -Iinclude -c src/Engine/Memory/LinearAllocator.cpp -o /home/ghost/Github/2D-3D-GameEngine/production-readiness-audit-nk6oi6z6/analyzer-LinearAllocator.o` |
| analyzer-Memory | PASS | 0 | `c++ -std=c++17 -O0 -DNDEBUG -Wall -Wextra -fanalyzer -Iinclude -c src/Engine/Memory/Memory.cpp -o /home/ghost/Github/2D-3D-GameEngine/production-readiness-audit-nk6oi6z6/analyzer-Memory.o` |
| analyzer-PoolAllocator | PASS | 0 | `c++ -std=c++17 -O0 -DNDEBUG -Wall -Wextra -fanalyzer -Iinclude -c src/Engine/Memory/PoolAllocator.cpp -o /home/ghost/Github/2D-3D-GameEngine/production-readiness-audit-nk6oi6z6/analyzer-PoolAllocator.o` |

## 9. Artifact inventory and final tree verification

Generated directory: `production-readiness-audit-nk6oi6z6/` (44 files). It contains nine compiler-generated object files, 26 check logs, six reconnaissance logs, two JSON command ledgers and one tool inventory JSON. No diagnostic source or script file was authored. The object files were neither linked nor executed. Exact filenames:

```text
analyzer-LinearAllocator.log
analyzer-LinearAllocator.o
analyzer-Memory.log
analyzer-Memory.o
analyzer-PoolAllocator.log
analyzer-PoolAllocator.o
checks-ledger.json
configure-debug.log
configure-release.log
debug-LinearAllocator.log
debug-LinearAllocator.o
debug-Memory.log
debug-Memory.o
debug-PoolAllocator.log
debug-PoolAllocator.o
recon-00.log
recon-01.log
recon-02.log
recon-03.log
recon-04.log
recon-05.log
recon-ledger.json
release-LinearAllocator.log
release-LinearAllocator.o
release-Memory.log
release-Memory.o
release-PoolAllocator.log
release-PoolAllocator.o
syntax-Application.log
syntax-Gamepad.log
syntax-InputSystem.log
syntax-IntegrationTest.log
syntax-Keyboard.log
syntax-LinearAllocator.log
syntax-LinearAllocatorTest.log
syntax-Memory.log
syntax-Mouse.log
syntax-PoolAllocator.log
syntax-PoolAllocatorTest.log
syntax-RefTest.log
syntax-ScopeTest.log
syntax-StressTest.log
syntax-main.log
tools.json
```

Final expected and verified tree additions are `.cursor/production-readiness-plan.md` and that dedicated diagnostic directory only. All original 95 tracked files, including all 63 historical build outputs, remain unchanged; no staged changes. HEAD and branch remain the baseline. Final `git diff --check` and `git diff --exit-code HEAD --` return 0, while `git status --short` reports only `?? .cursor/` and `?? production-readiness-audit-nk6oi6z6/`. The plan is the sole authored addition. Root README and .gitignore work is entirely future work. No roadmap item has been executed or marked complete.

## 10. Authorized implementation completion record — 2026-09-15

The user explicitly authorized GPT-6-Astra LOW to finish all 18 IDs, superseding the historical Freebuff-only execution wording above. Sections 1–9 remain the original audit record; their PENDING/baseline statements are historical and were not overwritten. Current item status and missing acceptance subcriteria are recorded in `.cursor/production-readiness-completion-report.md`.

Fresh inspection confirmed `dev/production-readiness`, HEAD `65db45e4e304cadf1297fdf6738e2596f457a891`, 28 modified tracked authored files, 63 generated paths already staged for index-only removal with local bytes present, two approved RefTest deletions, and real untracked partial implementation. The full plan and current source were read before edits. The initial fresh configure failed because ApplicationTest.cpp was referenced but absent. Existing partial work was integrated rather than reset or recreated wholesale.

Implementation includes checked allocator alignment/arithmetic/request/free contracts; unique transactional service ownership and actual failure injection; exception-safe single-owner application teardown; callback detachment; input edges/focus/Unicode bounds/stable gamepad slots; timing and framebuffer validation; separate NDEBUG-safe headless tests; target-based static CMake/install/export/consumer checks; clear-color sample with bounded smoke mode and optional diagnostics; honest README/development/release documents; ignores; CI configuration; warning/format policy; measured benchmarks and dependency notices.

Observed local results: 61 cases pass in Debug and Release, all 14 public headers compile independently, authored warnings are clean with Werror, ordinary Release is NDEBUG and uninstrumented, both consumer modes pass, and a candidate archive made from actual working files builds/tests. Four isolated memory regressions fail against HEAD and pass identical current-source checks. Five measured runs retain raw samples; real null-window lifecycle measurements perform 111 cycles per run with no remaining engine backings. Null platform is not physical GPU/window/controller verification.

Current acceptance status: INPUT-001, INPUT-002, INPUT-003, TIME-001, REPO-001 and API-001 are DONE for their listed deterministic/local acceptance. MEM-001, MEM-002, MEM-003, LIFE-001, BUILD-001, TEST-001, PLAT-001, PERF-001, CI-001, REL-001, DOC-001 and QUAL-001 are BLOCKED with implemented work and explicit missing subcriteria in the completion report. No roadmap ID was dropped or marked NOT APPLICABLE. Cross-cutting release gates remain mandatory.

Blockers: missing GCC ASan/UBSan runtimes prevent sanitizer linking/execution; missing clang-format 18 prevents formatter verification; dependency-host DNS fails; available GLFW is null-only and physical smoke fails explicitly; remote CI has not run; engine LICENSE/attribution requires owner confirmation; authorized secret-content release clearance is not established. No engine license was invented. Readiness is **NOT READY**, not a production completion claim.

Evidence: `.cursor/evidence/commands.json`, `readme-commands.json`, `benchmark-commands.json`, raw benchmark CSVs, baseline regression source/logs, repository-ignore/generated-byte checks, environment metadata, and final Git inventory. Original audit artifacts remain untouched. No index modifications, commits, pushes, branch changes, resets, cleans, reverts, system installations, secret reads or history rewriting were performed during this continuation. All newly authored files/artifacts remain in the repository.
