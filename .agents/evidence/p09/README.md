# Phase 09 evidence — scene, entities, and serialization

Date: 2026-11-16 (UTC). Branch:
`feat/production-readiness-p09-scene`. PR:
[NovrusShehaj/2D-3D-GameEngine#10](https://github.com/NovrusShehaj/2D-3D-GameEngine/pull/10),
merged as `451aa73`.

## Status

The in-house sparse-set scene, generational entities, core components, ordered
fixed/update systems, typed event bus, scene manager, and versioned JSON
serialization are implemented and Linux-verified. P09 is **COMPLETE (local
implementation)**; hosted CI and Windows/macOS execution remain blocked by the
Actions billing issue (B2).

## Scope delivered

- ADR 0001 selects the in-house sparse-set component store over EnTT for Gate A
  scale; no new dependency.
- 1-based `Entity { index, generation }`; destroy removes all components,
  increments the generation, and recycles the index; stale handles cannot read
  or add components.
- `Transform2D`, `Sprite`, `TilemapRef`, `Camera`, and `Tag` dense component
  pools.
- Ordered `SystemPhase::FixedUpdate` and `Update` system execution.
- Typed `EventBus` with safe dispatch/unsubscribe.
- Canonical fixed-order JSON with `format: GameEngine.Scene`, `version: 1`, and
  only-present component fields.
- `SceneManager` transactional load/transition/unload through the asset cache;
  a failed transition keeps the previous scene.
- Committed `tests/assets/scene-v1.json` fixture and byte-stable round-trip;
  unknown newer versions fail with a clear error.

## Local verification

| Check | Result | Log |
| --- | --- | --- |
| GCC Debug/Release/Sanitize full CTest | pass; 5/5 registrations, 85 engine cases | `debug-ctest.log`, `release-ctest.log`, `sanitize-ctest.log` |
| Clang Debug/Sanitize full CTest | pass; 85 cases, zero warnings | `clang-*-ctest.log` |
| Post-merge `main` re-run, all five presets | pass; 5/5 registrations and 85 cases each | `main-*-ctest.log`, `main-*-test-cases.log` |
| Entity create/destroy/handle reuse/staleness | pass | `*-test-cases.log` |
| Iteration during destruction | pass; copied handle list survives all destroys | `*-test-cases.log` |
| Component add/get/remove and stale-add rejection | pass | `*-test-cases.log` |
| Fixed/Update system order | pass | `*-test-cases.log` |
| Typed events and unsubscribe | pass | `*-test-cases.log` |
| Serializer load -> save byte-normalisation | pass | `*-test-cases.log` |
| `scene-v1.json` fixture round-trip | pass; byte-identical canonical output | `scene-v1.json`, `*-test-cases.log` |
| Unknown newer version | pass; clear version error | `*-test-cases.log` |
| Scene transition entity/asset baselines | pass; zero live assets after release | `*-test-cases.log` |
| Public headers with only `-Iinclude` | pass; 41/41 | `public-header-check.log` |
| Installed-header seam check | 41 headers, no test-only symbols | `installed-header-check.log` |
| Relocated consumer | exit 0 | `install.log`, `consumer-*.log` |
| Source archive | builds; unit and graphics labels pass | `source-archive-*.log` |
| Format / actionlint / YAML+JSON / diff | pass | `format-check.log`, `actionlint.log`, `static-parse.log`, `git-diff-check.log` |

Environment: GCC 16.2.1, Clang 23.1.3, CMake 4.5.0, GLFW 3.4.0, Mesa 26.2.5
llvmpipe (LLVM 23.1.3), Linux 7.2.15. See `environment.log`.

## Acceptance

| Criterion | Result |
| --- | --- |
| Round-trip and version tests pass | **pass** |
| Scene transition leaks nothing | **pass**: entity count 0 after unload and asset live count 0 |
| Previous-version fixture maintained | **pass**: `scene-v1.json` committed; no v2 format exists yet |
| Hosted CI / Windows / macOS | **not met** — Actions jobs blocked before start (B2); no runner execution |

The scene model is deliberately Gate-A scale: sparse-set component pools, not
an archetype ECS. Prefab inheritance, 3D components, networking replication,
async loading, hot reload, and an editor remain out of scope.
