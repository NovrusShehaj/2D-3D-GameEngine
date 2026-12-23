# Recast & Detour navigation dependency

recastnavigation v1.6.0 (Recast, Detour, DetourCrowd), zlib licence, upstream
https://github.com/recastnavigation/recastnavigation
Commit: `6dc1667f580357e8a2154c28b7867bea7e8ad3a7` (tag `v1.6.0`, latest release
at integration time, 2026-11-17).
Archive SHA256: `f565cc91b85df95a656cfc672e41c02e8aa44ba2363905aa8277ce20ea87491d`.
`Detour/Include/DetourNavMesh.h` SHA256 (checked at configure time):
`09e9bf590eea65048eb4646f5561023e2894d53cb774a869f175d17e96a735cb`.

`cmake/RecastDependency.cmake` fetches the unmodified full-commit archive, verifies
its hash and compiles the Recast, Detour and DetourCrowd sources into a private
object library linked into the static Engine library. Upstream's own CMake project
(demo, tests, install rules) is not used. DetourTileCache, DebugUtils and the demo
are not compiled. Engine public headers expose no Recast/Detour types; installed
consumers need no Recast headers. Source archives contain this pin and notice, not
the upstream tree; the first configuration needs network access or a FetchContent
cache. Offline builds: extract the verified archive and configure with
`-DFETCHCONTENT_SOURCE_DIR_RECASTNAVIGATION=/absolute/path/to/recast-source`
(trusted local input; the caller verifies its provenance).

Integration review: zlib permits static redistribution; altered versions must be
marked (none are). Detour tile data is produced in-process by the engine's
`Navigation::BuildTile` from validated geometry and copied into the navigation
mesh; the engine never loads Detour tile blobs from files, so Detour's trusting
in-place tile parser is not exposed to untrusted input. Sanitizer builds instrument
the upstream sources together with the engine adapter. This records the
integration review, not a complete upstream security audit. Upgrades require a
pin/hash/notice update and the navigation regression suite.

## Local modification: proximity-grid hash overflow (P23)

`DetourCrowd/Source/DetourProximityGrid.cpp`'s `hashPos2` multiplies signed ints
(`x * 73856093`), which overflows for grid cells beyond about +/-29: undefined
behaviour that UBSan reports as soon as DetourCrowd agents move a few hundred
metres from the origin (first seen in `NavigationTests`'s agent baseline and the
OpenWorld traversal; logs in `.agents/evidence/p23-p25/diagnostic/`). Upstream
`main` still contains the same code (checked 2026-11-17), so there is no
upstream fix to backport. `compat/DetourProximityGrid.cpp` is the upstream
v1.6.0 file with that single function rewritten in unsigned arithmetic and
plainly marked as altered (zlib clause 2); on two's-complement targets it
produces the same hash bits. `proximity-grid-overflow.patch` is the minimal
diff. CMake verifies the upstream file's SHA256
(`ba4acb2161cfca60ec10669eafc665230150b6856efa33c0afa0c39f321a2521`) before
compiling the compat copy (SHA256
`97b739d1e922e913135286da8134789a0ffe0e143830b3c49b81be4596599e06`) in its place;
the caller's source tree is never modified. The compiled navigation library is
therefore not entirely upstream-unmodified.
