# Lua 5.5.1

Official source archive: https://www.lua.org/ftp/lua-5.5.1.tar.gz
SHA256: `1c4b4068d67061f2a2231ad2b5422e77acea1487ea9890f6320af614f4373dce`.
The unmodified `src/` files and upstream README are vendored under the Lua MIT
licence (copyright 1994–2026 Lua.org, PUC-Rio). The full notice is in LICENSE
and remains embedded in lua.h. See ADR 0009 for the sandbox and integration.

The VM is compiled privately as C++, which Lua officially supports; its error
unwinding consequently runs C++ binding destructors. The standalone lua/luac
programs and io/os/package/debug/coroutine initializers are not linked/opened by
the sandbox. Only the engine boundary is public. Engine sanitizers instrument
all compiled VM sources. Upgrades require hash/licence and malicious-corpus tests.

Integration review (2026-11-17): MIT is compatible with this static distribution.
The official 5.5.1 bug list was checked: GC parameters and coroutines are not
exposed; NaN numeric-for and negative-zero folding remain upstream semantic
limitations. Details and primary links are in THIRD_PARTY.md. This is not a
complete security audit or a claim of process isolation.
