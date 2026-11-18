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
