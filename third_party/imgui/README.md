# Dear ImGui dependency (developer tools only)

Dear ImGui v1.91.9b, MIT, upstream https://github.com/ocornut/imgui
Commit: `f5befd2d29e66809cd1110a152e375a7f1981f06`.
Archive SHA256: `85f4ce357df05bcc331b587f01976f47fb55f19fadf477a7907289686bc3f4c8`.

Used only by the optional `GameEngine::DevUI` target (`-DENGINE_BUILD_DEVUI=ON`,
default OFF). `cmake/ImGuiDependency.cmake` fetches the unmodified full-commit
archive and verifies its hash; it is not configured at all when the option is
off. The engine library, the installed package and shipping sample packages do
not contain ImGui code (`scripts/check_no_imgui.py` verifies this with `nm`).

Only the core files are compiled (`imgui.cpp`, `imgui_draw.cpp`,
`imgui_tables.cpp`, `imgui_widgets.cpp`). The upstream platform/renderer
backends are not used: `src/DevUI/DevTools.cpp` feeds input from the engine
`InputSystem` and draws through the engine `RenderDevice`. Build definitions:
`ImDrawIdx=unsigned int`, `IMGUI_DISABLE_OBSOLETE_FUNCTIONS`,
`IMGUI_DISABLE_DEFAULT_SHELL_FUNCTIONS`. The bundled ProggyClean font is part of
the upstream sources and licence.

For offline builds extract the verified archive and configure with
`-DFETCHCONTENT_SOURCE_DIR_IMGUI=/absolute/path/to/imgui-source`. That override is
trusted local input: the caller must verify its provenance. Upgrades require a
pin/hash/notice update and the DevUI tests (`tests/devui/`).
