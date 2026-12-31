# Diverged branch triage: `fix/perch-fixes-on-b` and `fix/fedora-static-libstdcxx-docs`

Status record for the two branches left behind when PRs #23 and #24 were closed.
It answers one question per branch: is there any change on it that `main` does
not already have, and if so should it be ported or retired?

**Conclusion: both branches are fully absorbed. Nothing needs cherry-picking and
no follow-up PR ports code. The recommendation is to retire both branches.**

This document is the evidence for that conclusion. No branch was deleted.

## Method

1. `git merge-base origin/main <branch>` and
   `git rev-list --left-right --count origin/main...<branch>` for divergence.
2. `git cherry origin/main <branch>` for patch-equivalent commits.
3. Subject matching against every non-merge commit on `main`, for commits that
   were reworked (rebased, squashed or resolved differently) and so have a
   different patch id.
4. Per-commit content checks: for each commit not patch-equivalent, every
   added line of 25+ characters was searched for in the corresponding `main`
   file. This is what distinguishes "reworked but present" from "lost".
5. A three-way `git merge-tree --write-tree origin/main <branch>` to see what a
   merge would actually add to `main` today.
6. `git revert --no-commit <commit>` and `git apply -R --check` against `main`,
   as negative controls that the branches are *not* reverse-applicable.

Both branches share the merge base `163304710` (the `feat/production-readiness-p12-p13-gameplay-slice`
tip), so both are 118 commits behind `main` and predate the entire P14–P25 3D
stack, the ENG-P0/P1 stabilization and the audit follow-ups.

## `fix/perch-fixes-on-b`

Tip `7986aa3` (2026-12-23), diverged **+37/−118** from `main`: 36 non-merge
commits plus one merge of `#19` into `fix/p01-t01-windows-build`.

### Commits on the branch that are not on `main`

All 36 are present on `main`. 13 are patch-identical; the other 23 were reworked
during the merges of #22, #19 and #20 and are present with a different patch id.
`a4e43fb` and `d75500d` are two attempts at the same MSVC change and both map to
`9fa6f5f`, so the row count of 36 includes a duplicate subject.

| Branch commit | Subject | `main` counterpart | Verdict |
| --- | --- | --- | --- |
| `da72d84` | docs: add the production readiness audit and engineering roadmap | `7d08a13` | Present (identical patch) |
| `8fb807d` | fix(save): never let an unvalidated primary replace the last good backup | `5a2bcf8` | Present (identical patch) |
| `56d9bec` | fix(json): parse into a typed, bounded tree instead of flattened leaves | `a6ef1a5` | Present (reworked as `a6ef1a5`) |
| `bc2889f` | fix(scene): decode scenes into staged storage and commit only on success | `8dcc9f6` | Present (reworked as `8dcc9f6`) |
| `ebf3fcf` | fix(scene): give entity handles a world domain and retire wrapped slots | `54c6c45` | Present (reworked as `54c6c45`) |
| `6a44ef6` | fix(scene): defer system edits during dispatch and keep event handler identity | `471fad8` | Present (reworked as `471fad8`) |
| `be2eba6` | fix(physics2d): round contact snaps outward and let one-way sides pass | `67745b2` | Present (reworked as `67745b2`) |
| `bb4f25e` | fix(animation): own clips across copies and keep the loop phase on large steps | `c16129e` | Present (identical patch) |
| `ddec435` | fix(render2d): include zoom and the true viewport origin in screen mapping | `7eaa4eb` | Present (identical patch) |
| `e667d92` | fix(assets): keep generations across Shutdown, check owners, hit the cache first | `b9661f4` | Present (reworked as `b9661f4`) |
| `dc87a0c` | fix(content): validate Tiled maps, binding files and file reads before use | `e74f3b6` | Present (identical patch) |
| `7faa7ee` | build: make the static C++ runtime an explicit, probed packaging option | `f8d5a7e` | Present (reworked as `f8d5a7e`) |
| `87f24fe` | fix(core): release the window after derived members and never call GL without a context | `b02ca16` | Present (reworked as `b02ca16`) |
| `b170f66` | fix(render): keep caller GL state intact and keep the previous object on failed creates | `8850d4f` | Present (reworked as `8850d4f`) |
| `039967d` | fix(core): count fixed steps without drift and keep input edges across idle waits | `7b166d4` | Present (reworked as `7b166d4`) |
| `dcf5083` | fix(platformer): record focus pauses, version replays, keep tap height and continue totals | `427ea3d` | Present (reworked as `427ea3d`) |
| `6932666` | ci: publish config, SHA and real test counts and fail on skips or sanitizer logs | `8ed37ec` | Present (reworked as `8ed37ec`) |
| `d320fd6` | build: fix the MSVC and AppleClang -Werror builds that failed on main | `bbfdcad` | Present (reworked as `bbfdcad`) |
| `69ca2b5` | fix(package): make Lumen Leap archives reproducible and self-describing | `c0a39a7` | Present (reworked as `c0a39a7`) |
| `e8050e7` | fix(save): bound the write read-back by the payload size | `b198973` | Present (identical patch) |
| `52f5233` | docs: add the integration manifest for the draft 3D stack | `def4bef` | Present (identical patch) |
| `834594a` | docs: record the ENG-P0/P1 milestone, Gate A candidate and evidence | `9066b86` | Present (reworked as `9066b86`) |
| `a65cb35` | docs: record that the candidate's hosted CI run was refused for billing | `d5286d1` | Present (reworked as `d5286d1`) |
| `533347a` | ci: run the workflow's Linux jobs locally while hosted Actions are blocked | `fbe3b35` | Present (identical patch) |
| `489a9fc` | ci: record the Phase 2 owner decisions and make the local runner the gate | `0ae3a01` | Present (reworked as `0ae3a01`) |
| `bc0cb4e` | ci: mount a writable HOME for container jobs in the local runner | `ab74c6d` | Present (identical patch) |
| `828413a` | P01-T01 Preserve UTF-8 paths in save diagnostics on Windows | `46726eb` | Present (identical patch) |
| `4f46462` | P01-T01 Exercise non-ASCII save, backup and failed read paths | `cfb6ab1` | Present (identical patch) |
| `50476d3` | P01-T01 Run the native Debug build and repeated unit gate locally | `0bc66d9` | Present (identical patch) |
| `e2b15ee` | [skip ci] P01-T01 Limit MSVC CRT exceptions and protect asset numeric limits on Windows | — | Present (absorbed into `a18e9cf`/`3f033db`) |
| `a4e43fb` | [skip ci] P01-T01 Make the native MSVC build and unit suite pass on Windows | `9fa6f5f` | Present (reworked as `9fa6f5f`) |
| `7de4ac4` | build: define NOMINMAX for AssetManager.cpp on Windows | — | Present (absorbed into `a18e9cf`) |
| `d75500d` | [skip ci] P01-T01 Make the native MSVC build and unit suite pass on Windows | `9fa6f5f` | Present (reworked as `9fa6f5f`; duplicate attempt with `a4e43fb`) |
| `ebf5703` | P01-T01 Keep Unicode asset, save-directory and sample paths intact on Windows | `f87abfa` | Present (identical patch) |
| `f9d5141` | fix(gameplay): anchor a jump to the launch surface | `02370a0` | Present (reworked as `02370a0`) |
| `7986aa3` | fix(physics2d,cmake): retire stale trigger crossings and arm the seam check | — | Present (absorbed into `db1cd01`/`a0848b8`) |

### The three commits with no `main` counterpart

These are the ones that needed a content check rather than a patch-id check.

**`7de4ac4` "build: define NOMINMAX for AssetManager.cpp on Windows".**
Adds a six-line `if(WIN32)` block setting `NOMINMAX` for one source file. All
five code lines are present verbatim in `CMakeLists.txt` on `main` (lines
307–311), absorbed when `a18e9cf` ("fix(windows): build P14-P15 targets with
MSVC /W4 /WX") rewrote the same region for a wider source list. `main` is also
strictly more complete: `AssetManager.cpp` additionally guards itself at the top
of the file (`#ifndef NOMINMAX / #define NOMINMAX`).

**`e2b15ee` "[skip ci] P01-T01 Limit MSVC CRT exceptions and protect asset numeric
limits on Windows".**
Replaces a blanket `_CRT_SECURE_NO_WARNINGS` in `engine_apply_warnings` with a
per-source list. Every added line of that list is present on `main`, and the
blanket definition is gone from `engine_apply_warnings`. `main`'s list is longer
than the branch's because later work (`a18e9cf`, the Scene3D/OpenWorld tests)
extended it. The change is present and superseded, not lost.

**`7986aa3` "fix(physics2d,cmake): retire stale trigger crossings and arm the seam
check".**
The branch's own commit message says it "ports the two fixes from
`perch/3863802b` that this tree does not already have". Both fixes were already
on `main` (via `db1cd01`/`a0848b8`) when this commit was written:

- *Stale trigger crossings.* `World::Remove` drops the dead id from
  `m_Crossings` on `main` with the same comment and the same deliberate
  exception for `m_Pairs`, added by `db1cd01` and refined by `a0848b8`. The
  regression test `RemovedBodyPublishesNoStaleEnter` in
  `tests/physics2d/Physics2DTests.cpp` is on `main` byte-for-byte, registered in
  `main()`.
- *The installed-header seam check.* `cmake/CheckInstalledHeaders.cmake` on
  `main` is **blob-identical** to the branch version (`9a78d7b` both sides): the
  six real seam symbols, the source-tree self-check that fails on a rename, the
  empty-glob failure and `ALLOW_UNVERIFIABLE_SEAM_SYMBOLS` are all there.
- *Scene test.* `main` has `TestSerializerRejectsMalformedEntities` registered as
  `serializer_rejects_malformed_entity_arrays` with `error ==` assertions against
  `main`'s typed-JSON reader. The branch's looser `error.find(...)` variant
  targets the older flattened reader that `main` no longer uses, so porting it
  would *weaken* the assertions.

### What a merge would do today

`git merge-tree --write-tree origin/main origin/fix/perch-fixes-on-b` produces 32
conflicted files (README, `CHANGELOG.md`, `.agents/*`, `docs/*`, `CMakeLists.txt`,
`.github/workflows/ci.yml`, `AssetManager.*`, `Scene.*`, `SceneSerializer.*`,
`JsonAsset.hpp`, `Application.*`, `Physics2D/World.*`, `Platformer2D/main.cpp`,
`scripts/ci_summary.py`, `scripts/package_platformer.py` and their tests) and a
net tree delta of 788 files changed, **1,237 insertions and 138,986 deletions** —
because the branch predates the entire 3D stack, Lua, Recast and the streaming
work. Merging it would revert `main`.

### Recommendation: retire `fix/perch-fixes-on-b`

Nothing to cherry-pick. Delete the branch when convenient; if the owner prefers
to keep it as a record, it can stay without risk because it is a dead end. The
one thing worth keeping is the *reasoning* in `7986aa3`'s message about why
`m_Pairs` is deliberately not cleared in `Remove` — that contract is already
documented in `include/Engine/Physics2D/World.hpp` on `main`.

## `fix/fedora-static-libstdcxx-docs`

Tip `327f632` (2026-12-22), diverged **+1/−118** from `main`. One docs commit:
`docs: list libstdc++-static in Fedora prerequisites` ("Fixes #18"), adding
`libstdc++-static` to the two `dnf install` lines in `docs/development.md` and
`docs/getting-started.md`.

### Is it on `main`?

Not verbatim, and it should not be. `main` documents the same package, but as an
**opt-in packaging dependency** rather than a build prerequisite, because
`#19`/`f8d5a7e` made the static C++ runtime a packaging-only option
(`ENGINE_STATIC_CXX_RUNTIME`, default `OFF`):

- `docs/development.md` has a "Static C++ runtime (packaging only)" section that
  names `sudo dnf install libstdc++-static` and explains that debug, release,
  sanitizer and consumer builds never need it (issue #18).
- `docs/getting-started.md` states the base packages "are enough for every build
  and test preset" and lists `sudo dnf install -y libstdc++-static   # only for
  the `package` preset` separately.
- `CONTRIBUTING.md` and `docs/release.md` repeat the packaging-only framing, and
  the Fedora CI job deliberately builds *without* the archive to keep issue #18
  as a regression test.

A three-way merge today would add exactly two lines, and both would be wrong:
`libstdc++-static` in the unconditional `dnf install` block implies every build
needs it, which is precisely what `#19` changed. The branch's premise ("Fedora's
Platformer2D links with `-static-libstdc++`") no longer holds for the default
build.

### Recommendation: retire `fix/fedora-static-libstdcxx-docs`

Do not port. The documentation `main` has is more accurate than the branch's and
is verified by the Fedora CI job. Issue #18 stays closed.

## Answer to the acceptance criteria

| Criterion | Result |
| --- | --- |
| Table of unmerged changes per branch with a recommendation | Above: 36 branch commits all present on `main`; 1 docs commit superseded. Both branches recommended for retirement. |
| A PR porting useful fixes, with tests, if any are missing | **Not needed.** No change on either branch is absent from `main`, so there is nothing to port. |

## What the owner should do

1. Delete `fix/perch-fixes-on-b` and `fix/fedora-static-libstdcxx-docs` (or keep
   them as read-only records; neither can be merged).

   Deleting loses nothing. The commits stay reachable through the closed PRs'
   refs — `refs/pull/24/head` is still `7986aa3` and `refs/pull/23/head` is still
   `327f632` on `origin` — so both tips can be restored from those refs, and
   every commit's *content* is already on `main`. If you would rather have a
   durable name, create an archive tag before deleting; this document does not
   create one.

2. Update the external tracking ledger by hand. The "Stale - confirm purpose"
   note on `fix/perch-fixes-on-b` does not appear anywhere in this repository
   (the phrase exists only in this document), so the ledger lives outside the
   tree and this PR cannot close that item for you. [`docs/integration.md`](integration.md)
   now links this record, so the ledger entry only needs to point at it or be
   marked resolved.

This PR does not delete branches, does not touch repository settings, and does
not modify either branch.
