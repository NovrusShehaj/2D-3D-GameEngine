# Local run of the CI workflow (ENG-P0/P1 candidate)

Hosted GitHub Actions refuse every job on this repository for billing
(`../ci-status.log`), so the workflow's Linux jobs were run locally in
containers, twice, on the pushed branch tip `a65cb35` (the PR #19 head; `main`
is its ancestor, so the pull-request merge tree is the same tree). This is a
stand-in, not the hosted gate: ENG-P0-006 still needs two green hosted runs,
and the Windows and macOS jobs cannot run here.

## How

`run_ci_local.py` reads `.github/workflows/ci.yml`, expands each job's matrix,
and runs every job in a fresh container on a fresh shallow clone of the commit.
The `run:` scripts are taken verbatim from the workflow (only
`${{ matrix.* }}` is substituted) and run with GitHub's step rules:

- default shell `bash -e {0}`; `shell: bash` is
  `bash --noprofile --norc -eo pipefail {0}`;
- `GITHUB_ENV` lines carry into later steps; job-level `env` applies;
- after a failed step later steps are skipped unless `if: always()`;
  `if: matrix.mode == '…'` is evaluated per matrix entry;
- `actions/checkout` is the clone; `actions/upload-artifact` copies the
  listed paths and fails the job when `if-no-files-found: error` finds nothing;
- `CI`, `GITHUB_SHA`, `GITHUB_WORKSPACE`, `RUNNER_TEMP`,
  `GITHUB_STEP_SUMMARY` and `RUNNER_NAME` are set, so `scripts/ci_summary.py`
  records the commit and the local runner name.

`runner-selftest/` checks those rules with a throwaway workflow: an env value
carried through `GITHUB_ENV`, job env and matrix value visible, `false | true`
passing in the default shell and failing under `shell: bash`, the next step
skipped and the `always()` step run, job reported as failed.

Runner images:

| Workflow `runs-on` / `container` | Local image | Toolchain recorded in the logs |
| --- | --- | --- |
| `ubuntu-24.04` | `runner-image/Containerfile`: Ubuntu 24.04.5 plus the runner's preinstalled tools the steps assume (sudo, build-essential, cmake, git, python3) | GCC 13.3.0, Clang 18.1.3 (job installs it), CMake 3.28.3, Python 3.12.3, Mesa 25.2.8 llvmpipe under Xvfb |
| `container: fedora:43` | `fedora:43` | GCC 15.3.1 |

Differences from GitHub's runners: CMake 3.28.3 from Ubuntu instead of the
runner's newer Kitware build (the project needs 3.21); the host kernel is
Fedora's 7.3.6 under rootless podman; two jobs ran at a time on one machine
instead of one VM per job, so the job durations and benchmark CSVs are not
comparable to hosted timings.

Reproduce from the repository root:

```sh
podman build -t localhost/ci-local/ubuntu-24.04-runner:latest \
    .agents/evidence/eng-p0-p1/local-ci/runner-image
python3 .agents/evidence/eng-p0-p1/local-ci/run_ci_local.py --repo . \
    --branch fix/eng-p0-p1-gate-a-recovery --work build/ci-local/ws \
    --out build/ci-local/run-1
```

## Results

Run 1 started 2026-12-14T17:40:46Z, run 2 at 18:03:45Z, both on
`a65cb35d3f91dd9cb8996d68359132fbba5d8f28`. Counts are CTest registrations
from each job's `ci_summary.py` JSON (unit suites run twice inside the job via
`--repeat until-fail:2`).

| Job | Run 1 | Run 2 | Tests (passed/failed/skipped) | Sanitizer logs |
| --- | --- | --- | --- | --- |
| linux (Debug), GCC 13.3 | pass | pass | 6/0/0 | 0 |
| linux (Release), GCC 13.3, + benchmarks, install/relocate/consumer, source archive | pass | pass | 6/0/0, source archive 6/0/0 | 0 |
| linux (Sanitize), GCC 13.3 ASan+UBSan+LSan | pass | pass | 6/0/0 | 0 |
| clang (Debug), Clang 18.1.3 | pass | pass | 6/0/0 | 0 |
| clang (Sanitize), Clang 18.1.3 ASan+UBSan+LSan | pass | pass | 6/0/0 | 0 |
| graphics (llvmpipe, Xvfb) + Sandbox smoke | pass | pass | 5/0/0 | — |
| platformer slice (Release, Mesa) | pass | pass | 4/0/0 | — |
| audio (ThreadSanitizer), GCC 13.3 `libtsan` | pass | pass | 1/0/0 | 0 |
| fedora 43 (clean, no `libstdc++-static`) | pass | pass | 6/0/0 | — |
| format (clang-format 18.1.8) | pass | pass | — | — |
| windows (MSVC Debug) | not run | not run | needs a Windows runner | |
| macos (AppleClang Debug) | not run | not run | needs a macOS runner | |
| graphics (designated GL host) | skipped | skipped | `vars.ENGINE_GL_RUNNER` unset, as on GitHub | |

Within those jobs (see `run-*/logs/`):

- No compiler warnings in any build with `-DENGINE_WARNINGS_AS_ERRORS=ON`,
  under GCC 13.3, Clang 18.1.3 and GCC 15.3.1 (the branch had previously been
  built only with GCC 15.3.1 and Clang 21.1.8).
- The failure-propagation checks pass: `--intentional-failure` and an empty
  `--filter` both make `EngineTests` exit non-zero.
- Platformer: playthrough, real-binary replay and tutorial tests pass; the
  30-simulated-minute soak completes 34 loops; the `--check-resources` demo and
  the static-runtime package `--verify` both reach victory with hash
  `97471a34fb57eaac` and `assets=0 voices=0 gpu=0 memory_backings=0
  gpu_after_exit=0 orphaned_gpu=0`.
- The package archive is byte-identical across the two runs' independent
  container builds: sha256 `a5743a60aa87c504d0608e8cb7d61eb42ea9bb4bfe75141db2eb51635afc3772`
  (`run-*/evidence/*.sha256`).
- Fedora: `rpm -q libstdc++-static` reports it absent; the default Release
  build and unit tests pass; the `package` preset fails at configure with the
  `libstdc++-static` hint; after installing the archive the static package
  builds.
- The audio TSan job runs with GCC's own `libtsan`, which the development host
  lacks (the earlier local evidence used Clang's runtime instead).

## Files

- `run-1/`, `run-2/`: `results.json` (per-job and per-step outcomes),
  `logs/` (full job output with `##[step]` outcome lines), `summaries/` (the
  `GITHUB_STEP_SUMMARY` written by `ci_summary.py`), `evidence/` (each job's
  `ci_summary.py` JSON, JUnit XML and the package checksums). Packages, the
  Sandbox screenshot and benchmark CSVs were not kept.
- `run_ci_local.py`, `runner-image/Containerfile`: the runner.
- `runner-selftest/`: the throwaway workflow and its log.
