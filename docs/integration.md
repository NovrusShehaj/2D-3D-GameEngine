# Stack integration record (merged)

This records how the previously drafted 3D and stabilization work landed on
`main`. The original 2026-12-14 draft matrix (PRs #12–#17, their bases and
conflict lists) is preserved in git history and in the audit evidence; it is no
longer a current status document.

## Merged stack (2026-12-23/24)

| PR | Branch | Result |
| --- | --- | --- |
| #12 | `feat/production-readiness-p14-p15-render3d-lighting` | Merged through #12 (`a18e9cf` → main `43105ff`) |
| #13 | `feat/production-readiness-p16-p17-physics-animation` | Merged (`8ca215c` → main `339cdad`) |
| #15 | `feat/production-readiness-p18-p19-slice3d-devtools` | Merged (`ddaf6f1` → main `b662368`) |
| #16 | `feat/production-readiness-p20-p22-jobs-scripting-streaming` | Merged (`27106cc` → main `ecf9abd`) |
| #21 | `fix/p23-p25-audit-remediation` | Merged into #17, then main via `f09b015` |
| #17 | `feat/production-readiness-p23-p25-sandbox-gate-c` | Merged (`bc965ba` → main `0e359da`) |
| #22 | `perch/3863802b` | Merged (`a0848b8` → main `a3d160a`) |
| #19 | `fix/eng-p0-p1-gate-a-recovery` | Rebased onto #22/main; merged (`c3a9f94` → main `160d699`) |
| #20 | `fix/p01-t01-windows-build` | Rebased onto #19/main; merged (`3f033db` → main `583d039`) |
| #25 | `fix/audit-followups` | Merged (`e82e4b3` → main `3cf71ba`) |

#23 (`fix/fedora-static-libstdcxx-docs`) and #24 (`fix/perch-fixes-on-b`) were
closed as superseded: #19 made the static C++ runtime opt-in for packaging, and
#24's intended fixes are already present on `main` through #22/#19.
Rechecked against `bb8aeaf` on 2026-12-31: #23's
`327f632` only changed Fedora prerequisite docs; the package-only install
and failing missing-archive probe now document/test the correct scope.
#24's actual final two commits (`f9d5141`, `7986aa3`) implement launch
surface inheritance, retire unannounced crossings before EndStep, and make the
installed-header seam guard fail closed on empty scans/stale symbol names.
Current source and regression tests retain those changes. The historical
branch diffs include unrelated prior work; do not merge either stale branch.

## Integration resolutions worth retaining

- **Typed JSON + shared parser:** #22's decoder budget/kind behavior was merged
  into #19's typed bounded tree (`JsonAsset`); duplicate/trailing/overflow
  rejection remains in `PicoJsonImpl`/`JsonAsset` and `CheckedReader` drives
  scene, Tiled and binding decodes.
- **Scene v2 plus transactional decode:** `SceneSerializer` keeps 3D v2
  hierarchy data while decoding into staged storage and committing with
  `Scene::TakeContents`; successful loads swap the world ID, keep systems/event
  handlers, and leave the previous scene intact on failure.
- **Scene lifetime and 3D systems:** `Entity`/`AssetHandle` carry world/owner
  ids; `EventBus` retains handler identity; `SyncTransforms` and DevUI/tests were
  aligned with transactional loads. Lua entity handles carry the world id.
- **CI gates:** jobs publish configuration/head SHA/test counts and fail on
  missing reports, failed/skipped required tests or sanitizer logs; Fedora 43
  builds without `libstdc++-static` and tests the package configure failure;
  timeouts allow the repeated unit suites on slow hosted runners.
- **Windows:** UTF-8 save/asset/Tiled paths and the MSVC test build fixes are on
  main; `scripts/local_debug.py` and `scripts/ci_local.py` remain available as
  local reproduction helpers alongside hosted CI.
- **Audit follow-ups (#25):** Windows packages bundle `glfw3.dll` and the
  `stb_vorbis` notice, verify `APPDATA`/`LOCALAPPDATA` isolation and are
  structurally checked in the Windows job; glTF/packed-archive/sample paths
  stay UTF-8; `SyncTransforms` validates before writing and `ResolveRoot`
  prefers packaged assets over `./assets`; scene v3 adds persistent identities,
  references and migration fixtures (save v1, scene v1/v2/v3, bindings v1).

## Diverged branch triage (2026-12-31)

The dated [branch triage](branch-triage-2026-12-31.md) records 36 of 36
non-merge Perch commits as absorbed (13 patch-identical and 23 reworked),
the Fedora docs change as superseded, and the corrected three-way comparison.
Neither stale branch has a useful unported change. Retire or archive them
rather than merge them; no branch has been deleted.

## Current integration rules

1. Target `main`; keep one task or one coherent fix per commit/PR with tests.
2. Recompute `git diff --stat origin/main...<branch>` and run the hosted CI
   matrix; do not merge on stale checks.
3. Any conflict resolution must preserve both sides' safety properties
   (transactional decode, owner/generation checks, GL-state hygiene, replay
   determinism) and add a regression test when behavior changes.
4. Update [release notes](release.md), [CHANGELOG](../CHANGELOG.md) and the
   roadmap when a gate item or compatibility contract changes.
