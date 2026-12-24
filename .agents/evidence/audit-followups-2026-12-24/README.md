# Audit follow-up and Gate A evidence (2026-12-24)

Post-merge follow-up on `main` after PR #25 (`fix/audit-followups`, merged as
`3cf71bafd47a86212e241dd6558f40836c96f93f`). The candidate status is recorded in
[`docs/release.md`](../../../docs/release.md#release-gate-a-candidate-eng-p0p1);
PR #25 also landed the audit follow-up commits `c4cd808` (CI evidence:
tested head SHA, clean missing-JUnit failure and script tests), `b881c70`
(Windows packaging, notices and UTF-8 paths), `0ac19dc` (`SyncTransforms`
prevalidation and asset root precedence), `b27d1e7` (ENG-P2-003 scene identity
and migration fixtures) and `e82e4b3` (docs).

## Hosted runs

| Run | Trigger | Head SHA | Result | Jobs |
| --- | --- | --- | --- | --- |
| `51542000411` | pull_request (#25) | `e82e4b31` | success | 15 success, 2 expected skips |
| `51545516224` | push to `main` | `3cf71baf` | success | 15 success, 2 expected skips |
| `51549902221` | workflow_dispatch on `main` | `3cf71baf` | success | 15 success, 2 expected skips |

Runs `51545516224` and `51549902221` are the two complete green runs on the
final candidate commit `3cf71bafd47a86212e241dd6558f40836c96f93f`. Both include
the full Linux Debug/Release/Sanitize, Clang Debug/Sanitize, Fedora 43,
graphics, platformer, 3D slice, sandbox, DevUI, whole-suite TSan, 3D
ASan+UBSan, format and Windows MSVC jobs. The two expected skips are the
opt-in `graphics (designated GL host)` and `world streaming (two-hour soak)`
jobs (no designated GPU runner configured and no soak-hours input).

The Windows job in every run passed the 24-case Debug unit suite twice with
zero skips and ran `Package (Release) and verify package structure` (Release
`Scene3D` build, PE-import DLL bundling, `--verify-structure` layout, manifest,
licence/notice and DLL checks). The downloaded `evidence-windows` artifact from
run `51545516224` is summarized in `windows-package-artifact.log` and
`hosted-windows-debug-summary.json`; the package contains `glfw3.dll`,
`licenses/stb_vorbis.txt` and a matching SHA-256 sidecar. Run/job/step JSON and
a concise job log are kept alongside this file.

## Local verification before merge

- Linux (WSL Ubuntu 26.04, GCC 15.2.0, CMake 4.2.3), Debug build with
  `ENGINE_WARNINGS_AS_ERRORS=ON`: clean build; all 24 `unit`-labelled CTest
  entries passed, including `world-streaming`, `render3d-import`,
  `migration-contracts` and `script-tests`.
- Windows 11, VS 2022 Build Tools, MSVC 14.44, Release `/W4 /WX`: build passed;
  `EngineTests` 153/153, `Physics3DTests`, `Render3DImportTests` and
  `MigrationContractTests` passed; Python packaging tests 9/9 passed. A local
  Release `Scene3D` package bundled `glfw3.dll` and `licenses/stb_vorbis.txt`
  and passed `--verify-structure`. Local Smart App Control blocked unsigned
  test/sample executables (`StreamingTests` and packaged runs); hosted Windows
  CI covers the Windows unit suite and package structure, and Linux covers
  `StreamingTests`.
- `scripts/format.py --check` with clang-format 18.1.8 passed.

## Gate A status on `3cf71baf`

Gate items A1-A8, A12 and A15 are met on the candidate; A9 is met locally and
A14 for the source and Linux package, and Windows packages now carry their
required DLLs and notices with structural verification. Still open and outside
code-only work: A10 reference-machine frame timings (Fedora 43 laptop and
Windows 11 machine), A11 packaged Windows runtime run on a Windows OpenGL host
and fresh-machine replay, A13 independent tutorial execution, and the physical
GPU/audio/controller/DPI/focus checklist. Gate A is not passed, no release or
tag has been created, and `ENG-P2-004`/`ENG-P3-003` remain future roadmap work.
