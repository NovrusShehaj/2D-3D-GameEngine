# Phase 06 evidence — render core (OpenGL 3.3 device layer)

Date: 2026-11-16 (UTC). Branch:
`feat/production-readiness-p06-render-core`. PR:
[NovrusShehaj/2D-3D-GameEngine#7](https://github.com/NovrusShehaj/2D-3D-GameEngine/pull/7),
merged as `9b5715d`.

## Status

The render device, RAII resources, state, counters, shader diagnostics, image
tests, and textured-quad Sandbox are implemented and **Linux-verified on Mesa
llvmpipe**. The local implementation is complete, but P06 remains **PARTIALLY
COMPLETE** because its acceptance explicitly requires the CI software renderer.
Hosted CI and Windows/macOS execution are not claimed because GitHub Actions
still fail before any job starts due to the repository billing block (B2).

## Scope delivered

- `Render::RenderDevice`: viewport/clear, blend/depth/scissor state, texture
  binding, uniforms, indexed and non-indexed draw submission.
- Move-only RAII `Shader`, `VertexBuffer`, `IndexBuffer`, `Texture2D`, and
  `Framebuffer`; GL objects release on the main thread before context teardown.
- GLSL compile/link failures return an invalid object, expose `GetError()`, and
  log compiler output plus source lines around the failing line.
- Draw-call, state-change, GL-error, and live-resource counters. The live count
  covers programs, buffers, textures, framebuffers, renderbuffers, and vertex
  arrays.
- 64×64 offscreen RGBA8 image tests for a coloured triangle and a textured
  quad, with tolerance-based channel comparison and explicit teardown checks.
- Sandbox draws a full-screen textured quad and supports `--screenshot PATH`
  (binary PPM).

## Local verification

| Check | Result | Log |
| --- | --- | --- |
| GCC Debug/Release/Sanitize full CTest | pass; 4/4 registrations including `render-core` | `debug-ctest.log`, `release-ctest.log`, `sanitize-ctest.log` |
| Clang Debug/Sanitize full CTest | pass; zero warnings | `clang-debug-ctest.log`, `clang-sanitize-ctest.log` |
| Render tests, all five configurations | pass on Mesa llvmpipe | `*-render-tests.log` |
| Render tests, hardware Mesa | pass | `hardware-render-tests.log` |
| Coloured-triangle image test | pass within tolerance | `*-render-tests.log` |
| Textured-quad image test | pass within tolerance | `*-render-tests.log` |
| Shader syntax error | failed object, source-line log, no crash | `debug-render-tests.log` |
| Zero live GL resources after teardown | pass | `*-render-tests.log` |
| Sandbox 120 frames, llvmpipe, vsync off | pass; ~263 FPS | `sandbox-120-frames.log` |
| Sandbox textured-quad screenshot | pass; 1280×720 PNG | `sandbox.png`, `sandbox-screenshot.log` |
| Public headers with only `-Iinclude` | pass; 20/20, no platform/graphics path | `public-header-check.log` |
| Installed-header seam check | 20 headers, no test-only symbols | `installed-header-check.log` |
| Relocated consumer | exit 0 | `install.log`, `consumer-*.log` |
| Source archive | builds; unit and graphics labels pass under llvmpipe | `source-archive-*.log` |
| Format / actionlint / YAML+JSON / diff | pass | `format-check.log`, `actionlint.log`, `static-parse.log`, `git-diff-check.log` |

Environment: GCC 16.2.1, Clang 23.1.3, CMake 4.5.0, GLFW 3.4.0, Mesa 26.2.5
llvmpipe (LLVM 23.1.3), Linux 7.2.15. The dependency prefix is temporary and
not part of the repository. See `environment.log`.

## Acceptance

| Criterion | Result |
| --- | --- |
| Coloured triangle within tolerance on llvmpipe | **pass** |
| Textured quad within tolerance on llvmpipe | **pass** |
| Shader syntax error returns failed object + logged message | **pass** |
| Zero live GL objects at shutdown | **pass** |
| Sanitizer configurations green locally | **pass** |
| Sandbox draws textured quad | **pass**; `sandbox.png` |
| CI software renderer green | **not met** — hosted Actions blocked before job start (B2); jobs defined |
| Windows/macOS render execution | **not met** — no host/runner execution |

The image tests use tolerance rather than exact equality so llvmpipe and
hardware Mesa agree. The screenshot is a visual artifact, not a substitute for
physical-GPU or other-OS verification.
