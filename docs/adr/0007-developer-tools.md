# ADR 0007: Developer tools and the 3D vertical slice (P18–P19)

- Status: accepted (P18/P19, 2026-11-16)

## Context

P19 asks for an optional Dear ImGui developer UI that shipping builds exclude,
with a performance overlay, log console, scene inspector with edit and save,
hot reload of textures, shaders and scenes, and physics debug toggles. P18
needs a 3D vertical slice (Gate B) whose level the inspector can edit and save
(B8) and whose shipping build contains no developer-UI code.

## Decisions

1. **Two layers.** Profiler, log history, GPU timer, `AssetManager::Reload`
   and `HotReloader` live in the engine library: they have no third-party
   dependency, are useful without a UI (tests, logs, captures) and cost nothing
   when unused. Only the ImGui overlay is optional. Alternative rejected:
   putting everything behind `ENGINE_BUILD_DEVUI`, which would make hot reload
   and profiling untestable in shipping configurations.
2. **`DevUI` is a separate target, off by default, never installed.** The
   engine never links it, and its public header exposes no ImGui type. A
   shipping build therefore cannot contain ImGui by construction;
   `scripts/check_no_imgui.py` (nm + strings, with a positive control) verifies
   it on the library, the sample executables and every package.
3. **ImGui is pinned like Jolt:** a full-commit archive with a SHA-256
   (`cmake/ImGuiDependency.cmake`), version v1.91.9b (before the 1.92 texture
   API rework), core files only, `ImDrawIdx=unsigned int`,
   `IMGUI_DISABLE_OBSOLETE_FUNCTIONS`. No upstream backend is used.
4. **Engine-owned platform and renderer glue.** Input comes from
   `InputSystem` (keys, mouse, wheel, UTF-8 text) instead of
   `imgui_impl_glfw`, which would install GLFW callbacks the engine already
   owns. Drawing goes through `RenderDevice` (own shader, dynamic buffers,
   font texture), so GL state stays consistent with the device's cache and
   every object appears in `GetLiveResourceCount()`. No `imgui.ini` is written.
5. **Overlay input policy.** No keyboard navigation: the overlay takes the
   keyboard only while a widget is active, so gameplay keys work with it open.
   Hosts hide consumed input from the game (`Keyboard/Mouse::OnFocusLost`).
   The tools are never created during replays, keeping recordings identical.
6. **Reload in place, keep the old on failure.** `AssetManager::Reload` swaps
   content inside the existing asset object, so handles and raw pointers stay
   valid; a failed read/parse/decode/compile changes nothing. The reloader
   polls modification times (portable, no platform watchers), drops entries
   whose handle went stale, and holds no references. Scenes are validated in a
   scratch scene before replacing the live one.
7. **The slice's level is data.** Lantern Yard's level is a scene JSON file of
   `Tag` + `Transform3D` entities whose tag names the kind. The same file feeds
   the game, the inspector (edit + Save, refusing unloadable edits) and hot
   reload, which rebuilds the level while keeping progress. Physics bodies are
   created from the scene by the game, not serialized (P16 left physics
   authoring out of the scene format).
8. **Determinism carries over from 2D.** The slice reads only consumed
   `ActionFrame`s; Jolt is built cross-platform deterministic. Within a
   compiler/platform build, one recording reproduces the gameplay hash in the
   headless fake-platform test at 30, 60, 144 and 1000 FPS, in the real debug
   and release binaries, and in the package. Raw physics floats are not
   guaranteed bit-identical across hosts, so CI checks replay self-consistency
   and the recorded hash is owner-host evidence (`--exact-hash`).

## Consequences

- Shipping and developer builds differ only by the option and the samples'
  `DevToolsHost` (no-op stand-in without it).
- The ImGui version is frozen until a deliberate upgrade (pin, hash, notice,
  DevUI tests). The 1.92 texture rework would require renderer changes.
- Hot reload is polling-based and development-only; it is not meant for
  shipping content updates.
- Hard limits: 64 profiled scope names per frame; the inspector edits the
  engine's built-in components only (no reflection system); the overlay is a
  developer aid, not a level editor (excluded by the roadmap).
