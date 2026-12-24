# ADR 0012: Support matrix, reference machines, CI capacity and save compatibility

- Status: accepted (owner decisions, 2026-12-14); hosted CI note updated 2026-12-23
- Numbering: 0004/0005 and 0007-0011 were taken by the P14-P25 branches (now merged).

> **Update 2026-12-23.** The repository is public and hosted GitHub Actions now
> run the workflow's Linux, Windows and Fedora jobs; the local runner is a
> fallback/reproduction helper rather than the gate of record. The support
> matrix (Linux and Windows supported, macOS unsupported) and save
> compatibility decisions below are unchanged.

## Context

The audit roadmap (`.agents/ENGINE_PRODUCTION_READINESS_AUDIT_AND_ROADMAP.md`
§20) leaves four owner decisions open before Phase 2: the OS support matrix
(including macOS), the reference machines for performance budgets, CI
capacity, and how long saves stay loadable. ENG-P0-006 cannot close without
the first and third. Hosted GitHub Actions refuse every job on this private
repository for billing (PR #19, runs 49332973500 and 49333687306, 2026-12-14);
the only hosted run that executed (48478424241, 2026-12-10) had Linux green and
Windows/macOS red at build. No macOS machine is available.

## Decisions

1. **Supported platforms: Linux x86-64 and Windows 11 x64. macOS is
   unsupported for now.** Linux means the Fedora 43 reference image plus
   Ubuntu 24.04 with GCC 13 and Clang 18 (the CI images); Windows means
   Visual Studio 2022 (MSVC 19.4x) with vcpkg GLFW. macOS has no CI job, no
   package and no release-gate claim; the existing `if(APPLE)` build settings
   stay but are untested. This is the roadmap's "ratify and publish the
   narrower contract": Gate A's macOS items leave its scope. Re-entry needs a
   macOS machine or runner, the AppleClang job green twice, and a decision on
   OpenGL's deprecation there. Alternative rejected: keeping macOS on hosted
   runners only (10× minute cost, no way to check it locally).

2. **Reference machines: one Linux machine and one Windows 11 x64 machine.**
   - Linux: the maintainer's Fedora 43 laptop: Intel Core Ultra 5 235U,
     integrated Intel graphics (Arrow Lake, Mesa 25.3.6), 15 GiB RAM.
   - Windows: the maintainer's Windows 11 x64 machine; CPU, GPU, RAM and
     driver are recorded with its first measurement.

   Every measurement records the exact hardware, OS build, driver, power plan
   and vsync setting, and follows the audit's §17 method (packaged Release,
   1920×1080, vsync off, warm-up, three 10-minute loops). The 2D frame-time
   budget (Gate A10) is measured on both. Limit: the Linux machine's
   integrated GPU is below the §17 "B" desktop profile (GTX 1650 class), so
   3D budgets (S2/S6) need a discrete-GPU machine before any 3D performance
   claim; revisit before ENG-P9-001 measures 3D scenes.

3. **CI capacity: the local runner is the gate of record until hosted runners
   are available.** `scripts/ci_local.py` runs `.github/workflows/ci.yml`'s
   jobs with GitHub's step rules: the Linux jobs in containers (a
   digest-pinned Ubuntu 24.04 runner image, `scripts/ci_local.Containerfile`,
   and `fedora:43`) on the Linux reference machine, the Windows job directly
   on the Windows reference machine, and the designated-GPU job on the Linux
   reference machine's real GPU.
   - A release candidate needs two complete green runs on the candidate
     commit (Linux jobs, Windows job, designated-GPU job), with the results
     committed under `.agents/evidence/`. Every other pull request needs one
     green run of the Linux jobs on its head before merge.
   - The hosted workflow is kept (minus macOS) and becomes the gate again,
     with branch protection, once the owner restores Actions billing (fix the
     failed payment or raise the spending limit) or makes the repository
     public. A local run never replaces a hosted run that is available.
   - Self-hosted GitHub runners are deferred: it is unverified whether they
     start while the account is billing-blocked, and they add a permanent
     service on a personal machine.
   - Consequence: evidence depends on the maintainer's machines, so every
     record names the gate that produced it (hosted or local) and the host.

4. **Save compatibility.**
   - The current save format (`GameEngine.Save` version 1) is the first
     supported format: 1.0 and every later 1.x release load it.
   - Every save written by a 1.x release loads in every later 1.x release.
     Loading may migrate in memory; the first write after a migration keeps
     the previous file as the backup generation (the existing rotation).
   - A 2.x release loads the final 1.x save format for the whole 2.x line. A
     format older than that may be dropped only in a major release, announced
     in the release notes, and only after at least one release that converts
     it.
   - Saves newer than the build are rejected without writing
     (`SaveStatus::VersionTooNew`, unchanged).
   - Each supported version of an engine-owned persistent format (save
     envelope, scene, input bindings) keeps a committed fixture and a load
     test for as long as it is supported. ENG-P2-003 adds the migration
     contract tests (`tests/contracts/migrations`). Recorded replays are tied
     to the simulation version and are not covered.

## Consequences

- Gate A covers Linux and Windows: A1 builds and tests both, A11 packages
  both, A10 is measured on both reference machines.
- ENG-P0-006 closes with two green local runs of every applicable job on the
  candidate commit: the ten Linux jobs, the Windows job and the
  designated-GPU job.
- Phase 2 can start: ENG-P2-003 implements decision 4, and ENG-P9-001 uses
  the machines in decision 2.
