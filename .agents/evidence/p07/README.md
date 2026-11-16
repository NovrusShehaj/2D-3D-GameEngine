# Phase 07 evidence — asset system foundation

Date: 2026-11-16 (UTC). Branch:
`feat/production-readiness-p07-assets`. PR:
[NovrusShehaj/2D-3D-GameEngine#8](https://github.com/NovrusShehaj/2D-3D-GameEngine/pull/8),
merged as `a96c1f6`.

## Status

Asset-root resolution, path sanitisation, typed generational handles,
reference-counted caching, explicit unload/shutdown, PNG/JPEG/text/JSON loaders,
placeholders, and malformed-input tests are implemented and **Linux/llvmpipe
verified**. P07 is **COMPLETE (local implementation)**; hosted CI and
Windows/macOS execution remain blocked by the Actions billing issue (B2).

## Scope delivered

- `AssetManager` resolves `ENGINE_ASSET_ROOT`, working-directory `assets/`,
  executable-adjacent `assets/`, and packaged `share/GameEngine/assets`.
- `ResolvePath` rejects empty/absolute paths, `..` components, and canonical
  targets outside the root, including symlink escapes.
- `AssetHandle<T>` carries index+generation; stale handles cannot resolve.
- Cache keys are type+canonical path. `Load` increments references and
  deduplicates; `Release` destroys at zero; `Unload` destroys immediately;
  `Shutdown` releases every asset and returns the live count to zero.
- stb_image PNG/JPEG loading (memory-only, dimension/limit checked), text and
  shader-source loading, and picojson JSON flattened to dotted scalar paths.
- Missing, rejected, corrupt, or otherwise undecodable assets return a valid
  placeholder with a logged `GetError()`; texture placeholders use a small
  magenta/black texture when a renderer exists.
- Asset fuzz path: truncated/random images are decoded through the real
  stb_image wrapper under ASan/UBSan; malformed JSON is parsed by the
  instrumented picojson wrapper.

## Local verification

| Check | Result | Log |
| --- | --- | --- |
| GCC Debug/Release/Sanitize full CTest | pass; 4/4 registrations, 80 engine cases | `debug-ctest.log`, `release-ctest.log`, `sanitize-ctest.log` |
| Clang Debug/Sanitize full CTest | pass; 80 cases, zero warnings | `clang-*-ctest.log`, `clang-*-test-cases.log` |
| Post-merge `main` re-run, all five presets | pass; 4/4 registrations and 80 cases each | `main-*-ctest.log`, `main-*-test-cases.log`, `main-*-render-tests.log` |
| Handle reuse/staleness, double release, unload | pass | `*-test-cases.log` |
| Missing file / path traversal / symlink escape | pass; placeholders with causes | `*-test-cases.log` |
| JSON valid/corrupt | pass; nested/array queries and placeholder | `*-test-cases.log` |
| PNG + JPEG load/render | pass on llvmpipe | `*-render-tests.log` |
| Truncated/random image corpus under ASan/UBSan | pass; no crash/finding | `sanitize-render-tests.log`, `clang-sanitize-render-tests.log` |
| Zero live assets after shutdown | pass | `*-test-cases.log`, `*-render-tests.log` |
| Public headers with only `-Iinclude` | pass; 25/25 | `public-header-check.log` |
| Installed-header seam check | 25 headers, no test-only symbols | `installed-header-check.log` |
| Installed vendored notices | glad/stb/picojson licence + README files present | `installed-third-party.log` |
| Relocated consumer | exit 0 | `install.log`, `consumer-*.log` |
| Source archive | builds; unit and graphics labels pass under llvmpipe | `source-archive-*.log` |
| Format / actionlint / YAML+JSON / diff | pass | `format-check.log`, `actionlint.log`, `static-parse.log`, `git-diff-check.log` |

Environment: GCC 16.2.1, Clang 23.1.3, CMake 4.5.0, GLFW 3.4.0, Mesa 26.2.5
llvmpipe (LLVM 23.1.3), stb_image commit
`9600522de53973336fa033a289858a4354cbb04c`, picojson v1.3.0 commit
`25fc213cca61ea22b3c2e4db8def9927562ba5f7`. The dependency prefix is temporary
and not part of the repository.

## Acceptance

| Criterion | Result |
| --- | --- |
| No crash/sanitizer finding on malformed corpus | **pass locally**; parsers instrumented in ASan builds |
| Cache reports zero live assets at shutdown | **pass** |
| PNG/JPEG, text/shader source, JSON loaders | **pass** |
| Path traversal rejected, including symlink escape | **pass** |
| Integration loads a texture and renders it | **pass** on llvmpipe and hardware Mesa |
| Hosted fuzz/image CI green | **not met** — Actions jobs blocked before start (B2) |
| Windows/macOS asset execution | **not met** — no runner execution |

The fuzz corpus is deterministic but finite; it is not a substitute for a
continuous fuzzing service. The asset system is main-thread only and excludes
async loading, hot reload, cooking/compression, and model import.
