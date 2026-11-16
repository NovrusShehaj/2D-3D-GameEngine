# Phase 08 evidence — 2D rendering

Date: 2026-11-16 (UTC). Branch:
`feat/production-readiness-p08-render2d`. PR:
[NovrusShehaj/2D-3D-GameEngine#9](https://github.com/NovrusShehaj/2D-3D-GameEngine/pull/9),
merged as `70ab912`.

## Status

Sprite batching/atlases, Camera2D virtual resolution, chunked tilemaps, bitmap
text, debug draw, and Tiled JSON import are implemented and **Linux/llvmpipe
verified**. P08 is **COMPLETE (local implementation)**; hosted CI and
Windows/macOS execution remain blocked by the Actions billing issue (B2).

## Scope delivered

- `SpriteBatch` groups commands by sorting layer, blend mode, and texture;
  supports tint, flipX/flipY, rotation, origin, alpha/additive blend, and
  draw/sprite counters. `TextureAtlas` names source rectangles in a shared
  texture.
- `Camera2D` virtual resolution, zoom, integer scaling with centred letterbox,
  fractional aspect-fit fallback, and screen/world transforms.
- `Tilemap` plus `TilemapRenderer` with static 16×16-tile chunks.
- `TextRenderer` bakes the vendored public-domain font8x8 table into a
  nearest-filtered bitmap atlas; ASCII, tint, scale, and newlines.
- `DebugDraw` lines, filled/outlined rectangles, and text.
- `TiledLoader` orthogonal Tiled JSON with embedded tilesets, array tile data,
  tile layers, and object layers; external TSX and compressed data fail with a
  clear error.

## Local verification

| Check | Result | Log |
| --- | --- | --- |
| GCC Debug/Release/Sanitize full CTest | pass; 5/5 registrations | `debug-ctest.log`, `release-ctest.log`, `sanitize-ctest.log` |
| Clang Debug/Sanitize full CTest | pass; zero warnings | `clang-*-ctest.log` |
| Post-merge `main` re-run, all five presets | pass; 5/5 registrations each | `main-*-ctest.log`, `main-*-render2d-tests.log` |
| Sprite batching/sorting | pass; 4 sprites -> 1 draw, two textures -> 2 draws | `*-render2d-tests.log` |
| Tint/flip image test | pass within tolerance | `*-render2d-tests.log` |
| Camera resize/aspect policy | pass at 1280×720 and 1000×700 | `*-render2d-tests.log` |
| Bitmap text + debug draw | pass; non-background pixels present | `*-render2d-tests.log` |
| Tilemap/Tiled import | pass; tile + object layers loaded | `*-render2d-tests.log` |
| Tiled reference image within tolerance | pass | `sample-map-reference.png`, `*-render2d-tests.log` |
| 10,000-sprite baseline | one draw call; local ~8 ms on llvmpipe | `*-render2d-tests.log` |
| Public headers with only `-Iinclude` | pass; 34/34 | `public-header-check.log` |
| Installed-header seam check | 34 headers, no test-only symbols | `installed-header-check.log` |
| Installed vendored notices | glad/stb/picojson/font8x8 notices present | `installed-third-party.log` |
| Relocated consumer | exit 0 | `install.log`, `consumer-*.log` |
| Source archive | builds; unit and graphics labels pass under llvmpipe | `source-archive-*.log` |
| Format / actionlint / YAML+JSON / diff | pass | `format-check.log`, `actionlint.log`, `static-parse.log`, `git-diff-check.log` |

Environment: GCC 16.2.1, Clang 23.1.3, CMake 4.5.0, GLFW 3.4.0, Mesa 26.2.5
llvmpipe (LLVM 23.1.3), font8x8 commit
`8e279d2d864e79128e96188a6b9526cfa3fbfef9`. The dependency prefix is temporary
and not part of the repository. See `environment.log`.

## Acceptance

| Criterion | Result |
| --- | --- |
| Image tests pass per feature | **pass** on llvmpipe and hardware Mesa |
| Tiled sample map matches committed reference within tolerance | **pass** |
| Resize keeps aspect per documented policy | **pass** |
| Batching draw-call count for shared atlas | **pass** |
| 10k sprite baseline recorded | **pass locally** (not a gate; no reference machine) |
| Hosted CI software renderer | **not met** — Actions jobs blocked before start (B2) |
| Windows/macOS execution | **not met** — no runner execution |

The committed reference image was generated from the same deterministic
offscreen render path and is compared with a per-channel tolerance of 2/255.
