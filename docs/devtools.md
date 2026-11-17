# Developer tools (P19)

GameEngine has two layers of developer tooling:

- **Always available (engine library):** CPU scope profiler, in-memory log
  history, asynchronous GPU timer, in-place asset reload and a file-watching hot
  reloader. These have no third-party dependency and cost nothing when unused.
- **Optional overlay (`GameEngine::DevUI`):** a Dear ImGui overlay with a
  performance panel, log console, scene inspector, hot-reload panel and debug
  toggles. It is built only with `-DENGINE_BUILD_DEVUI=ON` and is never part
  of the installed package or of shipping builds.

Design rationale: [ADR 0007](adr/0007-developer-tools.md).

## Building with and without the overlay

```sh
# Developer build: engine + DevUI + samples with the overlay compiled in
cmake --preset devui
cmake --build --preset devui --parallel
ctest --preset devui

# Shipping build: no ImGui anywhere (the default for every other preset)
cmake --preset release
cmake --build --preset release --parallel
python3 scripts/check_no_imgui.py build/release/libEngine.a build/release/Scene3D build/release/Platformer2D
```

`ENGINE_BUILD_DEVUI` defaults to `OFF`. Dear ImGui v1.91.9b is fetched only when
it is `ON` (pinned commit and SHA-256 in `cmake/ImGuiDependency.cmake`; offline:
`-DFETCHCONTENT_SOURCE_DIR_IMGUI=/path/to/imgui`). The engine library never
links it, so `libEngine.a` has no ImGui symbols in either variant.
`scripts/check_no_imgui.py` fails if any given binary or archive contains ImGui
symbols or strings; `--expect-present FILE` is its positive control. The
packaging script runs the same check on every packaged executable.

## Using the overlay in the samples

Build with the `devui` preset and run `Scene3D` or `Platformer2D`. **F1**
toggles the overlay (`--devui` starts with it open). It never activates during
`--demo`/`--replay`, so recorded runs stay byte-identical.

| Panel | Contents |
| --- | --- |
| Performance | Frame-time graph (last 240 frames), CPU scopes from `ENGINE_PROFILE_SCOPE`, GPU frame time (`Render::GpuTimer`), Renderer3D draw/shadow/triangle/culling counts and its own GPU time, 2D draw calls, frame-arena and pool budgets, live GPU objects, assets, voices, entities and bodies |
| Log | Every log line since startup (bounded), level filters with counts, text filter |
| Scene | Entity list and component editors (tag, Transform2D/3D with Euler angles, Sprite, Camera, Hierarchy); add/destroy entities; **Save** |
| Hot reload | Watched assets, reload/failure counts, recent results with errors |
| Debug | 2D/3D collider drawing, pause simulation, single-step |

The overlay takes the mouse only while the cursor is over one of its windows
and the keyboard only while a widget is active (typing in a field, dragging a
value), so gameplay keys keep working with it open.

### Editing the Lantern Yard level

In `Scene3D` the inspector shows the level definition
(`assets/scene3d/level.scene.json`). Edit a transform or tag and press **Save**:
the file is rewritten atomically, the hot reloader notices the change and the
level is rebuilt in place, keeping lit lanterns, the gate and the player's
position. Save refuses edits that would make the level unloadable (for example
an unknown entity kind) and leaves the file unchanged. Editing the JSON in a
text editor works the same way.

Development builds read content from `<exe>/assets`, which the build refreshes
from `samples/Scene3D/assets`. To edit the source copy directly, run
`./build/devui/Scene3D --asset-root samples/Scene3D/assets`.

The `devui-scene3d-inspector` test drives exactly this flow with synthetic mouse
and keyboard input.

## Engine APIs

| Header | Use |
| --- | --- |
| `Core/Profiler.hpp` | `ENGINE_PROFILE_SCOPE("Name")` times a scope (string literal names). `Application` calls `Profiler::BeginFrame()` and instruments input, fixed update, update, render and present. `Profiler::GetLastFrame()` returns the previous frame's inclusive times, call counts and nesting depth; at most 64 names per frame, the rest are counted as dropped. |
| `Core/LogHistory.hpp` | `Log::History history(512); history.Attach();` keeps the newest messages (thread-safe) while still writing to stderr; `Snapshot()`, per-level counts, `Detach()` restores the default sink. |
| `Render/GpuTimer.hpp` | `Create()`, then `Begin()`/`End()` around a frame's GL work; `HasResult()`/`GetMilliseconds()` report a completed frame a few frames later without stalling. |
| `Assets/AssetManager.hpp` | `Reload(handle, error)` re-reads a text, JSON, texture or audio asset in place: handles and pointers stay valid; on failure nothing changes. `GetSourceFile(handle)` gives its file. |
| `Assets/HotReload.hpp` | `HotReloader reloader(assets); reloader.Watch(handle, callback); reloader.Poll();` polls modification times and reloads changed files, recording success/failure events. `WatchShader` recompiles a program from two text assets and keeps the previous program if the new source fails. `WatchScene` keeps a `Scene` loaded from a JSON asset, validating each new version first. |
| `DevUI/DevTools.hpp` | The overlay itself (DevUI builds only). See `samples/common/DevToolsHost.hpp` for a host that compiles to no-ops without the option. |

Hot reload is a development feature: it polls file times on the main thread
(the samples poll every 15 frames). A file caught mid-write fails to parse, is
reported, and is retried on its next change; the previous content stays in use.

## Tests

| Test | Covers |
| --- | --- |
| `engine-tests` (`profiler.*`, `log_history.*`, `hot_reload.*`) | Scope timing and capacity, log history bounds and threading, text/JSON/scene reload in place, failure retention, stale-handle cleanup, callbacks |
| `hot-reload-graphics` | Texture and shader reload on a real GL context: same handle renders new content, broken files keep the previous object, 26 texture reloads and 24 shader recompiles leave the GL object count unchanged |
| `render-core` (`TestGpuTimer`) | Timer queries produce a result and are released |
| `devui-headless` (DevUI builds) | Toggle, input capture, inspector edit and save through simulated clicks and typing, other panels, independent contexts |
| `devui-render` (DevUI builds) | Overlay pixels and font glyphs reach the framebuffer, scissor state restored, hidden overlay draws nothing, no GL object growth, all objects released |
| `devui-scene3d-inspector` (DevUI builds) | Gate B8: inspector edits and saves the Lantern Yard level; hot reload applies it; invalid edits are refused |
