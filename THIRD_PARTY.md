# Third-party dependencies and attribution

GameEngine itself is licensed under the [MIT License](LICENSE). Third-party
components remain under their own licences; this file defines how they are
acquired, pinned, attributed, and shipped.

## Dependency policy (Q3)

The project uses a hybrid policy. The category is chosen by dependency size and
packaging stability, not by convenience:

1. **System/platform dependencies.** OpenGL and GLFW are supplied by the host or
   by a prefix passed through `CMAKE_PREFIX_PATH`. The supported minimums are
   CMake 3.21, GLFW 3.3, a C++17 compiler, and an OpenGL 3.3 core
   implementation. Distributors must retain the upstream notices listed below.
2. **Vendored small libraries.** Single-file or small source libraries (for
   example image decoders, audio backends, or a generated GL loader) live under
   `third_party/<name>/`. The directory must contain the upstream source at a
   fixed version, the upstream licence text, and a short `README` recording the
   origin, version, commit hash, and local modifications.
3. **Pinned `FetchContent` for larger libraries.** Larger libraries that cannot
   reasonably be vendored are declared with CMake `FetchContent` and pinned to a
   full 40-character commit hash. Branches, moving tags, and unpinned URLs are
   forbidden. The resolved URL and hash are recorded in this file and in the
   phase PR.
4. **Package managers.** vcpkg, Conan, and similar tools are not adopted. If the
   project adopts one later, it must be a single project-wide decision with a
   lockfile and a matching update to this policy; mixing package managers and
   `FetchContent` for the same dependency is forbidden.

### Rules for every new dependency

- **Licence review first.** Accept MIT, BSD-2-Clause, BSD-3-Clause, Apache-2.0,
  ISC, zlib/libpng, and public-domain/CC0 code. GPL, LGPL, MPL, SSPL, and other
  copyleft or source-available terms require explicit owner approval and a
  distribution analysis before they are added. Unlicensed code is never added.
- **Pin the version.** Record the exact release, tag, and commit hash (or the
  exact system package version used for validation). Floating versions are not
  reproducible.
- **Record attribution.** Copy the upstream licence into
  `docs/dependency-notices/<name>.txt` or keep it inside
  `third_party/<name>/`. Update this inventory and `CHANGELOG.md`.
- **Keep the source candidate complete.** Add vendored roots to
  `scripts/source_archive.py` so a source candidate contains the dependency
  source and its licence.
- **Retain notices in distributions.** A binary or static-library distribution
  must include the licences and notices required by the linked dependencies.
- **Check security advisories.** Record the version and any relevant advisory
  status in the phase PR. Do not silently downgrade or skip a known fix.
- **Do not mix acquisition methods** for the same dependency.

## Current inventory

| Component | Version used | Licence | Acquisition | Notice |
| --- | --- | --- | --- | --- |
| GLFW | 3.3 minimum; 3.4.0 validated in Phase 00/01 | zlib/libpng-style | System package or `CMAKE_PREFIX_PATH` | [`docs/dependency-notices/GLFW.txt`](docs/dependency-notices/GLFW.txt) |
| glad OpenGL loader | 2.0.8; GL 3.3 core + `GL_KHR_debug` | Generated code: `(WTFPL OR CC0-1.0) AND Apache-2.0`; Khronos headers MIT | Vendored under `third_party/glad/` | [`third_party/glad/README.md`](third_party/glad/README.md), [`third_party/glad/LICENSE`](third_party/glad/LICENSE) |
| stb_image | commit `9600522de53973336fa033a289858a4354cbb04c`; PNG/JPEG only | Public domain or MIT | Vendored under `third_party/stb/` | [`third_party/stb/README.md`](third_party/stb/README.md), [`third_party/stb/LICENSE`](third_party/stb/LICENSE) |
| picojson | v1.3.0, commit `25fc213cca61ea22b3c2e4db8def9927562ba5f7` | BSD-2-Clause | Vendored under `third_party/picojson/` | [`third_party/picojson/README.md`](third_party/picojson/README.md), [`third_party/picojson/LICENSE`](third_party/picojson/LICENSE) |
| font8x8_basic | commit `8e279d2d864e79128e96188a6b9526cfa3fbfef9` | Public domain | Vendored under `third_party/font8x8/` | [`third_party/font8x8/README.md`](third_party/font8x8/README.md), [`third_party/font8x8/LICENSE`](third_party/font8x8/LICENSE) |
| Khronos OpenGL headers | System version used by the platform | MIT | System development package | [`docs/dependency-notices/Khronos.txt`](docs/dependency-notices/Khronos.txt) |
| OpenGL implementation | System driver / Mesa | Vendor or Mesa licence | System runtime and driver | Not bundled; retain the distributor's notices |
| Lua | 5.5.1, archive SHA256 `1c4b4068d67061f2a2231ad2b5422e77acea1487ea9890f6320af614f4373dce` | MIT | Vendored unmodified source; private C++ VM | [`third_party/lua/README.md`](third_party/lua/README.md), [`third_party/lua/LICENSE`](third_party/lua/LICENSE) |
| Dear ImGui (developer builds only) | v1.91.9b, commit `f5befd2d29e66809cd1110a152e375a7f1981f06` | MIT | Hash-verified FetchContent archive, only with `ENGINE_BUILD_DEVUI=ON` | [`third_party/imgui/README.md`](third_party/imgui/README.md), [`third_party/imgui/LICENSE.txt`](third_party/imgui/LICENSE.txt) |
| Recast/Detour/DetourCrowd | v1.6.0, commit `6dc1667f580357e8a2154c28b7867bea7e8ad3a7` | zlib | Hash-verified FetchContent archive; private objects in the Engine library | [`third_party/recastnavigation/README.md`](third_party/recastnavigation/README.md), [`third_party/recastnavigation/LICENSE.txt`](third_party/recastnavigation/LICENSE.txt) |

The source candidate contains the vendored glad, stb_image, picojson, and
font8x8 sources and no dependency binaries. The engine is built as a static library and
links the system dependencies at the consumer's link step; the consumer is
responsible for distributing the dependency binaries and notices it actually
ships. The installed package also carries the vendored licence/README files
under `share/doc/GameEngine/third_party/`.

GLM was linked before P05 for the mouse vector type. P05 moved the public API to
engine-owned `Vec2` and removed the GLM build dependency; `docs/dependency-notices/GLM.txt`
is retained for older source archives and historical attribution.

## P11 audio dependencies

| Dependency | Pin | Licence | Source/notice |
| --- | --- | --- | --- |
| miniaudio | 0.11.23 / `f40cf03f80cdb7e741d43e53b7e706e8c1394bcf` | MIT (selected) | `third_party/miniaudio/LICENSE` |
| stb_vorbis | `f0569113c93ad095470c54bf34a17b36646bbbb5` | MIT (selected) | notice embedded in `third_party/miniaudio/stb_vorbis.c`; extracted copy at `docs/dependency-notices/stb_vorbis.txt` |

Both are vendored and shipped in source archives; miniaudio is unmodified and
stb_vorbis has the documented immutable-CRC concurrency fix; installed packages
carry their notices and pin README. `tests/assets/audio/tone.*` are generated
440 Hz sine waves authored for these tests using FFmpeg, with no third-party
recording content.

## Build-only tools

CMake, GCC, Clang, Make/Ninja, Python, and clang-format are build and validation
tools, not linked engine dependencies. Their licences do not change the licence
of the engine, but their versions are recorded in the phase evidence so builds
are reproducible. None of them are redistributed as part of the engine.

## Adding or removing a dependency

A change that adds, removes, or upgrades a dependency must include:

1. A licence and security review in the PR.
2. The exact version and commit hash (or system package version).
3. A notice file and an update to this inventory.
4. A source-archive update when the dependency is vendored.
5. A `CHANGELOG.md` entry and any compatibility or migration note.
6. A sanitizer/integration test that exercises the dependency through the real
   API, not only a stub.

Removing a dependency follows the same process in reverse: remove the notice
only after no shipped target links it, update the inventory and changelog, and
verify the source archive no longer contains it.

## Release obligations

Before tagging a release:

- Check that every linked dependency appears in this inventory.
- Confirm the notices in `docs/dependency-notices/` are current.
- Confirm `LICENSE` and `THIRD_PARTY.md` are present in the source archive and
  installed package.
- Re-run the secret scan in [`docs/security-scan.md`](docs/security-scan.md).
- Record the dependency versions and licences in the release notes.

This policy is a project decision (Q3), not legal advice. The owner remains
responsible for the final distribution review.

## P14–P15 model import and reference assets

- cgltf 1.15 header, pinned commit `85cd62382dfea638278962690cf515023f33ed00`,
  MIT. Unmodified private implementation; source/licence/checksums in
  `third_party/cgltf/`. Parser, engine adapter and image decoder are instrumented
  together in ASan/UBSan builds; bounded path/allocation checks precede unpacking.
- Khronos glTF-Sample-Assets pin `f0920f5b32d172a30efe3f9257e965918831e6ea`:
  BoxVertexColors by Marco Hutter (2023), CC0-1.0; MetalRoughSpheres by Ed Mackey,
  copyright 2017 Analytical Graphics, Inc., CC-BY-4.0. Upstream model/buffer/image
  bytes are unchanged. Metadata/full licence texts/checksums are retained in
  `tests/assets/gltf/`. The rendered spheres reference is derived with changed
  engine lighting/environment/tone mapping and retains the same attribution.
  Cube ray-traced references derive from the CC0 model. Other corpus fixtures
  and scene geometry are engine-authored. These are test/sample assets; they
  are not dependencies of the installed engine library.

## P16–P17 physics and animation

Jolt Physics 5.6.0, commit `e77f175595e64cb44218cc9d9d56fc365ad0e36a`, MIT.
`cmake/JoltDependency.cmake` verifies the full-commit archive SHA256;
`third_party/jolt/` carries its licence, pin and offline instructions. Jolt source
is fetched at configure time (not embedded in the source archive). P20 applies
a documented upstream job-completion backport through a reviewed include overlay;
the source tree and solver remain unchanged. See `third_party/jolt/README.md`.
Installed packages carry libJolt plus its notices. ADR 0005 records the allocator,
jobs and deterministic-build settings. Real physics tests and sanitizer builds
exercise the library through the engine adapter. The animation fixture and its
generator are engine-authored MIT content with no external motion/model assets.

## P18 Lantern Yard content

`samples/Scene3D/assets/scene3d/` is engine-authored MIT content produced by
`samples/Scene3D/tools/generate_assets.py` (deterministic; `--check` detects
drift): the level scene JSON and synthesized WAV audio. `models/humanoid.gltf`
is a copy of the engine-authored P17 animation fixture
(`scripts/generate_animation3d_fixture.py`). `demo.rec` was recorded by the
`Scene3DPlaythrough --record` autopilot. No external assets are used. The
Lantern Yard package carries the licences of the code linked into the game
(glad, stb, picojson, font8x8, miniaudio, cgltf, Jolt) plus the GLFW,
Khronos and stb_vorbis notices.

## P19 developer tools (Dear ImGui)

Dear ImGui v1.91.9b, commit `f5befd2d29e66809cd1110a152e375a7f1981f06`, MIT,
archive SHA256 `85f4ce357df05bcc331b587f01976f47fb55f19fadf477a7907289686bc3f4c8`.
`cmake/ImGuiDependency.cmake` fetches the unmodified archive only when
`ENGINE_BUILD_DEVUI=ON` (default OFF); `third_party/imgui/` carries the licence,
pin and offline instructions. Only the optional `GameEngine::DevUI` target links
it. The engine library, the installed package and the sample packages contain
no ImGui code (`scripts/check_no_imgui.py`, run by `scripts/package_sample.py
--verify`), so shipping builds have no ImGui notice obligation. Developer builds
that are redistributed must include `third_party/imgui/LICENSE.txt`. The
bundled ProggyClean font is part of the upstream sources and licence.

## P20–P22 dependencies and content

Lua 5.5.1 is from the [official release archive](https://www.lua.org/ftp/)
(published 2026-07-24); the archive checksum and unmodified source are recorded
in `third_party/lua/`. MIT permits static distribution with its notice. The
installed library contains the private VM; installed packages include its licence.
The engine opens a restricted library subset, accepts text only, and applies
memory/instruction caps; this is not process isolation against native VM bugs.

Reviewed [upstream bug list](https://www.lua.org/bugs.html#5.5.1) on 2026-11-17:
four listed 5.5.1 bugs concern GC parameter arithmetic, NaN numeric-for semantics,
negative-zero folding, and coroutine-close diagnostics. Script-controlled GC and
coroutines are absent from this sandbox. NaN-for/negative-zero semantics remain
upstream limitations; no memory-safety fix is knowingly omitted from the exposed
API based on that review. This is an integration/advisory check, not a complete
security audit. Future upgrades must rerun the malicious corpus and sanitizers.

P20 backports Jolt's already-completed-job barrier publication/capture-lifetime
fix from v5.7.0; `third_party/jolt/` retains the exact minimal patch, upstream
Git blob and checksums. TSan and a late-barrier regression exercise it with
Jolt's worker pool enabled. No third-party source was patched silently.

`tests/assets/scripts/controller.lua` and all terrain/house data produced by
`tools/AssetCooker --terrain-grid` are engine-authored MIT content. No external
terrain dataset, script library or world artwork is redistributed. Existing
Khronos fixtures retain their original attribution.

## P23–P25 dependencies and content

Recast/Detour/DetourCrowd v1.6.0 (Mikko Mononen and contributors), zlib licence,
commit `6dc1667f580357e8a2154c28b7867bea7e8ad3a7`, archive SHA256
`f565cc91b85df95a656cfc672e41c02e8aa44ba2363905aa8277ce20ea87491d`.
`cmake/RecastDependency.cmake` fetches the unmodified archive (or the documented
offline override), checks a header hash and compiles the Recast, Detour and
DetourCrowd sources privately into the Engine static library. Notices:
`third_party/recastnavigation/`. Installed packages and the OpenWorld package
carry `LICENSE.txt`. zlib permits static redistribution. One file is altered and
plainly marked (zlib clause 2): `third_party/recastnavigation/compat/DetourProximityGrid.cpp`
computes DetourCrowd's proximity-grid hash in unsigned arithmetic because the
upstream signed multiplication overflows (undefined behaviour found by UBSan; still
present upstream). CMake checks the upstream file's hash before substituting the
compat copy; the minimal patch ships with the notices.
Jolt's vehicle constraint is part of the existing Jolt pin (no new dependency).

`samples/OpenWorld/assets/openworld/` (the 13-joint walker glTF and synthesized
engine/ambient/rain/footstep WAVs, generated by
`samples/OpenWorld/tools/generate_assets.py`, `--check` detects drift), the world
layout and cooked archives produced by `OpenWorld --cook`, and the P24 reference
images are engine-authored MIT content. No external models, textures, audio,
terrain data or navigation data are redistributed.
