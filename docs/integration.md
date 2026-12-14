# Integration manifest for the draft stack

ENG-P0-007 (finding F15). This file is the current record of how the draft
pull requests relate to `main` and to the stabilization candidate, which
commits matter when they are restacked, and what each future integration must
show before it merges. It replaces the dated status prose in the older master
roadmap for these questions. Recompute it (commands at the end) whenever
`main`, the candidate, or a draft head moves.

Recorded 2026-12-14 from local refs that match GitHub (`git fetch` not needed;
`gh pr view` confirmed every head and base).

- `main` = `1633047` (merge of #14).
- Candidate = branch `fix/eng-p0-p1-gate-a-recovery`, 18 commits ahead of
  `main`, 0 behind; code-complete at `d320fd6` (later commits are
  documentation and evidence only). It is the proposed base for every restack
  below; see `.agents/evidence/eng-p0-p1/` for its baseline test logs.

## Branch matrix

Δ is ahead/behind. "3-dot files" is `git diff --name-only main...<tip>`.
Conflicts are from `git merge-tree --write-tree` (no checkout, no merge).

| Draft (PR) | Head | Live PR base | Δ vs PR base | Merge base with main | Δ vs main | 3-dot files | Conflicts vs `main` | Conflicts vs candidate |
|---|---|---|---|---|---|---|---|---|
| p14-p15-render3d-lighting (#12) | `fa2fb03` | `main` (recorded `71e9c2f`) | 10/0 | `c85deba` | 5/5 | 133 | 3 (docs) | 10 |
| p16-p17-physics-animation (#13) | `660af83` | `fa2fb03` | 3/0 | `c85deba` | 8/5 | 218 | 3 (docs) | 10 |
| p18-p19-slice3d-devtools (#15) | `8338164` | `660af83` | 8/0 | `780a08e` | 13/2 | 310 | 0 | 10 |
| p20-p22-jobs-scripting-streaming (#16) | `8317d25` | `8338164` | 5/0 | `780a08e` | 18/2 | 496 | 0 | 18 |
| p23-p25-sandbox-gate-c (#17) | `c7b4c9b` | `8317d25` | 16/0 | `780a08e` | 34/2 | 747 | 0 | 18 |

GitHub state: all five are open drafts. #12 is CONFLICTING/DIRTY against
`main`; #13, #15, #16 and #17 are MERGEABLE/UNSTABLE against their stacked
bases (their checks are red or absent). The integrated phase branches p05–p13
are ancestors of `main` (0 ahead) and are archive candidates only.

### Conflicts against `main`

#12 and #13 fork from `c85deba` (the work-in-progress P12–P13 commit) and
conflict only in `.agents/production-readiness-master-roadmap.md`,
`CHANGELOG.md` and `README.md`: both lines appended status text to the same
sections. Resolution: keep `main`'s text and add the draft's entries as new
sections; no code is involved. #15–#17 contain `780a08e` (the tree of `main`
except the #11/#14 merge commits) through merge `1e8122e`, so they merge into
`main` without conflicts.

### Conflicts against the candidate

These are not inherited reversions: each is a file that both the draft and
this stabilization changed, and each must be resolved by keeping the
candidate's fix and re-applying the draft's feature on top.

| Files | Drafts | Reason and required resolution |
|---|---|---|
| `include/Engine/Scene/Scene.hpp`, `include/Engine/Scene/SceneSerializer.hpp`, `src/Engine/Scene/SceneSerializer.cpp` | all | D12 adds the v2 hierarchy format to the same `Load`. Port v2 onto the staged decoder (ENG-P0-004) and the checked reader; keep world-epoch handles (ENG-P1-001). This is ENG-P3-003. |
| `include/Engine/Gameplay/SaveGame.hpp`, `samples/Platformer2D/PlatformerGame.cpp`, `src/Engine/Input/ActionMap.cpp` | #12, #13 | They carry `c85deba`'s WIP versions; keep the candidate (validated saves, typed bindings, recorded focus pause, continue totals). |
| `src/Engine/Assets/{JsonParser.hpp,PicoJsonImpl.cpp,JsonAsset.cpp}`, `include/Engine/Assets/{JsonAsset.hpp,AssetHandle.hpp,AssetManager.hpp}`, `src/Engine/Assets/AssetManager.cpp` | #16, #17 | D16's depth/node limits and Shutdown-generation fix are already ported here (typed tree, owner-checked handles, lookup before I/O). Keep the candidate and re-add only D16's async loader, archive and hot-reload entry points. |
| `src/Engine/Core/Application.cpp`, `samples/Platformer2D/main.cpp`, `tests/render/RenderTests.cpp` | #15–#17 | The candidate moved window/context teardown to `~Application`, added tick accounting and GL-state checks; D15's profiler/tool hooks must be re-applied on top. |
| `CMakeLists.txt`, `scripts/package_platformer.py`, `docs/getting-started.md`, `.github/workflows/ci.yml`, `README.md`, `CHANGELOG.md`, roadmap | #12–#17 | Build options (static runtime), CI gates and docs changed on both sides; merge both, keep the candidate's gates. |

## The four commits named by the audit

| Commit | Where | Finding |
|---|---|---|
| `c85deba` wip(p12-p13) | `main`, all drafts | Fork point of #12/#13. 61 files; the WIP gameplay that `main` later finished in `cd7fd9e` and `3988648`. Any restack of #12/#13 must take `main`'s (now the candidate's) versions of these files. |
| `cd7fd9e` style (on `main`) and `7e82506` style (on #12) | `main` / #12–#17 | Same message, 19 files each, and all 19 resulting blobs are byte-identical. They cannot conflict; when #12 is recut onto the candidate, drop `7e82506` (empty after rebase). |
| `1e8122e` merge of `780a08e` into #15 | #15–#17 | Brings `main`'s finished slice into the stack. Do not replay it during a restack: rebase the #15 work onto the candidate and drop the merge, or the gameplay changes are duplicated. |

## Fixes to extract

| Fix | Source | Status |
|---|---|---|
| Jolt job-completion barrier `98932fb` (6 files, 452 lines: patch, compat header, hash, test) | #16 | Cherry-picks cleanly onto #13's head `660af83` (`merge-tree` exit 0). Not applicable to `main`, the candidate or #12, which have no Jolt (`cmake/JoltDependency.cmake` is introduced by #13). Extract it into the #13 restack before any physics integration (ENG-P4-001). |
| AssetManager Shutdown generation retention | #16, inside the feature commit `4ed8d67` (not separable) | Ported independently in `e667d92` (ENG-P2-001) with owner checks, retired slots and lookup before I/O. Drop D16's version when restacking. |
| JSON depth/node limits | #16 `4ed8d67` | Ported as part of the typed parser in `56d9bec` (ENG-P0-003). Drop D16's version. |

## Rules for every proposed integration

1. Target the candidate (or `main` once the candidate merges), never the top
   of the stack. Order: #12 recut (renderer only, ENG-P3-003), #13 with
   `98932fb`, #15 tools and slice separately, #16 optional workloads, #17 one
   module at a time.
2. Recompute this manifest's row and the merge tree for the proposed merge;
   every conflict must be explained in the PR, and there must be zero
   unexplained inherited reversions (a 3-way merge that still drops a change
   from the base is a blocker).
3. Attach a baseline test log for the target and the same matrix for the
   merge result: the CI gates in [development](development.md#ci-gates) with
   real counts, plus the Gate A checks that CI cannot run.
4. Re-run the §10 probes of the audit on the merged tree.

## Recompute

```sh
git rev-list --left-right --count main...<tip>
git merge-base main <tip>
git diff --name-only main...<tip> | wc -l
git merge-tree --write-tree --name-only --no-messages <base> <tip>
git merge-tree --write-tree --name-only --merge-base 98932fb^ <target> 98932fb
for n in 12 13 15 16 17; do
  gh pr view "$n" --json number,baseRefName,baseRefOid,headRefOid,mergeable,mergeStateStatus
done
```
