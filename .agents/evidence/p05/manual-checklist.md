# Phase 05 manual platform checklist — NOT EXECUTED

This checklist is part of the Phase 05 acceptance criteria. It requires a human
at a physical Windows, macOS, and Linux session. **No item below has been
executed.** Do not mark any item pass until it is run and the result is recorded
with the OS, GPU/driver, and date.

## Windows (pending)

- [ ] Resize the window and confirm `Resize` and `FramebufferResize` events.
- [ ] Move between 100% and 150%/200% display scaling and confirm
      `ContentScale` plus framebuffer dimensions.
- [ ] Minimize/restore; confirm the loop waits and does not spin.
- [ ] Request fullscreen with no monitor and confirm clean failure.
- [ ] Focus another application and confirm keyboard/mouse state resets.
- [ ] Connect/disconnect a controller and confirm hotplug state reset.

## macOS (pending)

- [ ] Resize the window and confirm `Resize` and `FramebufferResize` events.
- [ ] Move between Retina and non-Retina displays and confirm `ContentScale`.
- [ ] Minimize/restore; confirm the loop waits and does not spin.
- [ ] Request fullscreen with no monitor and confirm clean failure.
- [ ] Focus another application and confirm keyboard/mouse state resets.
- [ ] Connect/disconnect a controller and confirm hotplug state reset.

## Linux (pending on target hardware)

- [ ] Repeat the six checks above on a physical session.
- [ ] Record compositor/window-manager vsync behavior; the local real-display
      smoke is compositor-throttled (~1–1.6 FPS with vsync on).
- [ ] Run the CI graphics job under Xvfb; Xvfb is not installed on the local
      verification host.

The existing local evidence covers the code paths (event queue, content-scale
storage, focus-loss reset, fullscreen failure), but it is not a substitute for
per-OS manual execution.
