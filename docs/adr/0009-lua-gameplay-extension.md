# ADR 0009: Optional bounded Lua gameplay extension

Accepted for P21, 2026-11-17. The owner explicitly changed Q6 from C++ only to
implementing Lua, with iteration-time evidence. Lua is an additive gameplay
extension; C++ remains available. The combined P20–P22 branch is an owner override
to the proposed individual phase branches. Gate B/review/hosted gates stay open.

Choose Lua 5.5.1 over C#/a custom language: a compact MIT VM, no external runtime
installation and an engine-owned API with bounded memory/instructions. Pin the
official release archive and SHA256, vendor unmodified source/notices, and compile
the private VM as C++ (supported upstream) so Lua error unwinding runs binding
local destructors. No public header exposes lua_State or native VM access.

Each runtime owns one VM and borrows host scene/input/audio/physics/assets. Every
entrypoint, initialization, compile, update and numeric query is protected. Use a
tracked realloc allocator, instruction hook and explicit source/read/entity/voice
caps. Open a small base/math/table/string/UTF8 subset; omit IO, OS, packages, debug,
coroutines, file/dynamic code loading, metatable mutation, collection control,
script pcall/xpcall and string patterns/dump. Catchable instruction-hook errors,
new coroutines, GC finalizers and native backtracking would undermine the budget;
these facilities are not exposed. Host errors become Lua errors through the same
protected boundary. This is a language/API sandbox, not process isolation against
unknown native VM vulnerabilities.

Bindings operate on values and generational scene handles, never native pointers.
Scripts own their created entities and voices, with cleanup on replacement and
destruction. They can read/set live scene transforms, sample an immutable action
snapshot, play/stop bounded SFX, set bus volume, query 3D rays/sphere overlaps and
read capped text under the configured asset root. No file/OS write API exists.
A host explicitly grants these services; unavailable services return contained
errors. A failed update can leave earlier host mutations applied; it does not
promise an application-wide transaction.

Hot reload compiles/executes a fresh staging VM. Staging permits reads but refuses
host mutations, so syntax/runtime/budget failures keep the running VM and its
resources intact. On success swap VMs, release old owned entities/voices and
restart script-local state. Put gameplay effects in update(dt), not top-level
initialization. There is no implicit state migration. ReloadIfChanged reads only
the same root-confined source; poll it deliberately in development. Named events,
serialized script state, editor authoring, debugger integration and new scripting
languages are future work, not silent additions to P21.

Primary sources: https://www.lua.org/ftp/ (release/hash),
https://www.lua.org/manual/5.5/manual.html (protected calls, allocators and hooks),
and the vendored ldo.c C++ exception path. The corpus exercises root escape,
missing OS/file/dynamic-code APIs, uncaught errors, memory/loop/recursion limits,
reload failure and stale native handles. Tests also exercise each binding and
record actual source-reload latency alongside C++ gameplay compilation.
