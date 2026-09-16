# 0.1.0 foundation release candidate — NOT READY

Static C++17 source/library distribution is the proposed scope. No release, commit, push, or publication was performed. Verified locally: Linux GCC 15.3.1 CPU correctness in Debug/Release, target-based builds, public header compilation, and the consumer/source checks recorded in the completion report. Native lifecycle measurements use GLFW 3.5.1 null windows without a GL context. Physical GPU/controller/window support, other operating systems, remote CI, sanitizer runtime tests and formatting are not verified.

## Unresolved release gates

- Owner must confirm license grant, copyright holders and attribution. No LICENSE exists and no MIT grant is asserted.
- Sanitizer runtimes and clang-format 18 must be available; run the complete suites and fix findings.
- Remote CI must actually pass all jobs, including source package and formatting.
- Run the 120-frame smoke on a real supported context; manually check resize/high DPI, minimize/restore, focus, Unicode and controller reconnect. Record hardware, driver, context and vsync.
- Measure separate vsync-on pacing and vsync-off timing on the same graphics runner. Current CPU measurements cannot establish graphics performance.
- An authorized process must resolve release secret-content clearance without violating this session's no-secret-read constraint. Filename checks alone are not clearance.

## Compatibility and package contract

OpenGL 3.3 core is requested for the clear-color sample; no renderer is provided. Shared-library builds fail configure until an export policy exists. CMake 3.21 replaces 3.15 to support schema-3 presets. See development.md for input, allocator and hook API breaks. Package config discovers OpenGL, GLFW and GLM and exports GameEngine::Engine. Source candidates exclude generated outputs, audit binaries and private local files. Distribute confirmed engine license and dependency notices before publishing.

## Dependency attribution inventory

The local dependency source includes GLFW's zlib/libpng-style LICENSE.md and GLM's copying.txt (MIT or modified MIT alternatives in that file). Khronos core headers contain their own copyright/license notices. OpenGL is supplied by the system library/driver. These dependency terms do not grant a license to this engine. The exact source notices are copied into `docs/dependency-notices/` for review; packaged static dependencies/driver redistribution require selecting the applicable terms and retaining notices. No dependency binaries are bundled in the candidate source archive.

## Release checklist

Confirm all 18 roadmap acceptance rows in `.cursor/production-readiness-completion-report.md`, including partially blocked subcriteria. Rebuild a candidate source archive, run Debug/Release/sanitizers, verify relocated installation and clean exported paths, preserve raw five-run benchmarks, validate README commands, confirm licensing and all hardware/remote gates. An item with an unverified required subcriterion is BLOCKED, even if its code is implemented. No universal FPS claim is supported.
