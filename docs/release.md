# 0.1.0 foundation release candidate — NOT READY

Static C++17 source/library distribution is the proposed scope. No release or publication has been performed. Phase 00 committed the verified baseline to `main` through PR #1 (merge commit `06d110e`); see `.agents/evidence/p00/`.

Verified on Linux x86_64: CPU correctness in Debug, Release and ASan+UBSan configurations (61 cases, one CTest registration, zero sanitizer findings), target-based builds, all 9 public headers compiling standalone, a relocated package consumer, a source archive built from a clean tree, the pinned `clang-format` 18 check, and a self-terminating 120-frame clear-color smoke against a real OpenGL context. Those results are reproducible with the commands in [development](development.md); raw Phase 00 logs are in `.agents/evidence/p00/`.

Not verified: any operating system other than Linux, physical GPU/vsync pacing, physical controller hotplug, IME text input, remote CI execution, and distribution licensing.

## Unresolved release gates

- Owner must confirm license grant, copyright holders and attribution. No LICENSE exists and no MIT grant is asserted.
- Remote CI must actually pass all jobs. The workflow is configured and locally validated but has never executed, because the repository's GitHub Actions jobs do not start (billing).
- Manually check resize/high DPI, minimize/restore, focus, Unicode and controller reconnect on target hardware. Record hardware, driver, context and vsync.
- Measure separate vsync-on pacing and vsync-off timing on the same graphics runner. Current CPU measurements cannot establish graphics performance.
- An authorized process must resolve release secret-content clearance. Filename checks alone are not clearance.

## Compatibility and package contract

OpenGL 3.3 core is requested for the clear-color sample; no renderer is provided. Shared-library builds fail configure until an export policy exists. CMake 3.21 replaces 3.15 to support schema-3 presets. See development.md for input, allocator and hook API breaks. Package config discovers OpenGL, GLFW and GLM and exports GameEngine::Engine. Source candidates exclude generated outputs, audit binaries and private local files. Distribute confirmed engine license and dependency notices before publishing.

## Dependency attribution inventory

The local dependency source includes GLFW's zlib/libpng-style LICENSE.md and GLM's copying.txt (MIT or modified MIT alternatives in that file). Khronos core headers contain their own copyright/license notices. OpenGL is supplied by the system library/driver. These dependency terms do not grant a license to this engine. The exact source notices are copied into `docs/dependency-notices/` for review; packaged static dependencies/driver redistribution require selecting the applicable terms and retaining notices. No dependency binaries are bundled in the candidate source archive.

## Release checklist

Confirm all 18 roadmap acceptance rows in `.cursor/production-readiness-completion-report.md`, including partially blocked subcriteria. Rebuild a candidate source archive, run Debug/Release/sanitizers, verify relocated installation and clean exported paths, preserve raw five-run benchmarks, validate README commands, confirm licensing and all hardware/remote gates. An item with an unverified required subcriterion is BLOCKED, even if its code is implemented. No universal FPS claim is supported.
