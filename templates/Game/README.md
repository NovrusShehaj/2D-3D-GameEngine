# Standalone external game starter

Copy this entire directory into a new project. It uses the **installed** GameEngine
SDK (0.1-compatible); there is no engine source checkout, FetchContent, or
`add_subdirectory` dependency. Pick a mode once per build directory:

- `simulation` (default): dependency-free fixed ticks with no window.
- `2d`: a simple rectangle in a window with `SpriteBatch`.
- `3d`: a generated triangle, camera, and renderer.

Build and install a compatible SDK first (see the engine's development guide).
Use a desktop SDK plus its OpenGL/GLFW development dependencies for desktop modes.
The CMake 3.21+ commands below can run from any location; substitute the actual
absolute paths. On Windows add the same vcpkg toolchain and architecture as the SDK.

```sh
cmake -S "/path/to/my-game" -B "/path/to/my-game-build" \
  -DCMAKE_PREFIX_PATH="/path/to/installed-sdk" -DGAME_MODE=simulation \
  -DCMAKE_BUILD_TYPE=Release
cmake --build "/path/to/my-game-build" --config Release --parallel 2
ctest --test-dir "/path/to/my-game-build" -C Release --output-on-failure
cmake --install "/path/to/my-game-build" --config Release --prefix "/path/to/my-game-package"
```

Run the installed program from a foreign working directory using the executable
path (append `.exe` on Windows):

```sh
"/path/to/my-game-package/bin/ExternalGame" --check-assets
"/path/to/my-game-package/bin/ExternalGame" --frames 120
```

The desktop modes create a real window on the second command; omit
`--frames` for interactive use and close the window to quit. The asset check
does not initialize a window. Missing or empty `assets/title.txt` yields a
nonzero exit and a useful error rather than silently reading source assets.
A development-only explicit `--assets ROOT` is available for loose overrides;
do not pass it to package verification. Invocation via an executable path or
an explicit asset root is required rather than searching PATH or the current
directory.

## Edit, cook and package

Edit `assets/title.txt` and rebuild. Add required loose assets to the explicit
`required_assets` list in CMake; check all resources before your game opens
its window. Building copies the files even when no C++ recompilation is needed;
installing collects only this declared set. To generate a small optional example
terrain pack, configure with
`-DGAME_ASSET_COOKER=/path/to/sdk/bin/AssetCooker`. CMake then runs the installed
cooker with `--terrain-grid` and adds the resulting `world.pack` to the package.
The minimal sample does not stream that terrain yet; it is an example of the
cook/install rule. General manifest-based cooking depends on the next cooker
work and is not implied by this starter.

To create a ZIP, run this from the build directory after building:

```sh
cpack -C Release
```

The install/ZIP includes GameEngine's supplied attribution notices; set
`GAMEENGINE_NOTICES_DIR` if the SDK uses a custom layout. The desktop engine
still uses platform/OpenGL runtime dependencies. On Windows CMake installs known
runtime DLLs; extra redistributable dependencies may be supplied via
`GAME_RUNTIME_FILES` (semicolon-separated absolute paths). Review licensing
and required runtime DLLs on a clean target machine before distribution. This
is not a signed or universally self-contained release package.

The engine SDK relocation check copies the template out of the engine tree,
builds, edits, packages, relocates, and runs the asset check, then deliberately
removes the required asset. Simulation mode also runs fixed ticks. Desktop
asset checking does not certify a real GPU, driver or player experience.
An independent new developer's physical authoring/tutorial sign-off remains open.
